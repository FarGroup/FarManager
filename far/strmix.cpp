/*
strmix.cpp

Куча разных вспомогательных функций по работе со строками
*/
/*
Copyright © 1996 Eugene Roshal
Copyright © 2000 Far Group
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. The name of the authors may not be used to endorse or promote products
   derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// BUGBUG
#include "platform.headers.hpp"

// Self:
#include "strmix.hpp"

// Internal:
#include "RegExp.hpp"
#include "lang.hpp"
#include "config.hpp"
#include "pathmix.hpp"
#include "preservestyle.hpp"
#include "locale.hpp"
#include "encoding.hpp"
#include "string_utils.hpp"
#include "global.hpp"
#include "codepage.hpp"
#include "interf.hpp"

// Platform:

// Common:
#include "common/bytes_view.hpp"
#include "common/from_string.hpp"
#include "common/function_ref.hpp"

// External:
#include "format.hpp"

//----------------------------------------------------------------------------

static auto GroupDigitsImpl(unsigned long long Value, detail::locale const& Locale)
{
	wchar_t ThousandSeparator[]{ Locale.thousand_separator(), L'\0' };

	NUMBERFMT const Fmt
	{
		// Not needed - can't be decimal
		.NumDigits = 0,
		// Don't care - can't be decimal
		.LeadingZero = 1,
		.Grouping = Locale.digits_grouping(),
		// Don't care - can't be decimal
		.lpDecimalSep = ThousandSeparator,
		.lpThousandSep = ThousandSeparator,
		// Don't care - can't be negative
		.NegativeOrder = 1,
	};

	auto Src = str(Value);

	if (string Result; os::detail::ApiDynamicErrorBasedStringReceiver(ERROR_INSUFFICIENT_BUFFER, Result, [&](std::span<wchar_t> Buffer)
	{
		const size_t Size = GetNumberFormat(LOCALE_USER_DEFAULT, 0, Src.c_str(), &Fmt, Buffer.data(), static_cast<int>(Buffer.size()));
		return Size? Size - 1 : 0;
	}))
		return Result;

	// Better than nothing
	return Src;
}

string GroupDigits(unsigned long long Value)
{
	return GroupDigitsImpl(Value, locale);
}

string InsertRegexpQuote(string strStr)
{
	//выражение вида /regexp/i не дополняем слешами
	if (!strStr.empty() && strStr[0] != L'/')
	{
		strStr.insert(0, 1, L'/');
		strStr += L'/';
	}

	return strStr;
}

wchar_t* legacy::QuoteSpaceOnly(wchar_t* Str)
{
	if (!contains(Str, L' '))
		return Str;

	const auto QuoteChar = L'"';

	const auto
		Begin = Str,
		End = Str + std::wcslen(Str);

	const auto StartsWithQuote = *Begin == QuoteChar;

	if (!StartsWithQuote)
	{
		std::copy_backward(Begin, End + 1, End + 2);
		*Begin = QuoteChar;
	}

	const auto NewEnd = End + !StartsWithQuote;
	if (*(NewEnd - 1) != QuoteChar)
	{
		*NewEnd = QuoteChar;
		*(NewEnd + 1) = L'\0';
	}

	return Str;
}

void inplace::QuoteSpace(string& Str)
{
	if (Str.find_first_of(Global->Opt->strQuotedSymbols.Get()) != string::npos)
		quote(Str);
}

void inplace::QuoteOuterSpace(string& Str)
{
	if (!Str.empty() && (Str.front() == L' ' || Str.back() == L' '))
		quote(Str);
}

void inplace::cut_left(std::wstring& Str, size_t const CellsAvailable)
{
	for (;;)
	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);

		if (CharsConsumed == Str.size())
			break;

		Str.erase(0, is_valid_surrogate_pair(Str)? 2 : 1);
	}
}

void inplace::cut_left(std::wstring_view& Str, size_t const CellsAvailable)
{
	for (;;)
	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);

		if (CharsConsumed == Str.size())
			break;

		Str.remove_prefix(is_valid_surrogate_pair(Str)? 2 : 1);
	}
}

void inplace::cut_right(std::wstring& Str, size_t const CellsAvailable)
{
	size_t CharsConsumed{}, CellsConsumed{};
	chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
	Str.resize(CharsConsumed);
}

void inplace::cut_right(std::wstring_view& Str, size_t const CellsAvailable)
{
	size_t CharsConsumed{}, CellsConsumed{};
	chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
	Str.remove_suffix(Str.size() - CharsConsumed);
}

void inplace::pad_left(std::wstring& Str, size_t const CellsAvailable, wchar_t const Padding)
{
	for (;;)
	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);

		if (CellsConsumed == CellsAvailable)
			break;

		Str.insert(0, 1, Padding);
	}

}

void inplace::pad_right(std::wstring& Str, size_t const CellsAvailable, wchar_t const Padding)
{
	size_t CharsConsumed{}, CellsConsumed{};
	chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
	Str.append(CellsAvailable - CellsConsumed, Padding);
}

void inplace::fit_to_left(std::wstring& Str, size_t const CellsAvailable)
{
	truncate_right(Str, CellsAvailable);
	pad_right(Str, CellsAvailable);
}

void inplace::fit_to_center(std::wstring& Str, size_t const CellsAvailable)
{
	size_t CharsConsumed{}, CellsConsumed{};
	chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
	if (CellsConsumed < CellsAvailable)
	{
		const auto LeftPadding = (CellsAvailable - CellsConsumed) / 2;
		const auto RightPadding = CellsAvailable - CellsConsumed - LeftPadding;
		Str.insert(0, LeftPadding, L' ');
		Str.append(RightPadding, L' ');
	}
	else
	{
		truncate_right(Str, CellsAvailable);
	}
}

void inplace::fit_to_right(std::wstring& Str, size_t const CellsAvailable)
{
	truncate_right(Str, CellsAvailable);
	pad_left(Str, CellsAvailable);
}

// TODO: "…" is displayed as "." in raster fonts. Make it lng-customisable?
static const auto Dots = L"…"sv;

static auto legacy_operation(wchar_t* Str, int MaxLength, function_ref<void(std::span<wchar_t>, size_t, string_view)> const Handler)
{
	assert(MaxLength >= 0);
	const size_t Max = std::max(0, MaxLength);

	if (!Str || !*Str)
		return Str;

	const auto Size = std::wcslen(Str);

	if (Size <= Max)
		return Str;

	Handler({ Str, Size }, Max, Dots.substr(0, Max));
	return Str;
}

void inplace::truncate_right(string& Str, size_t CellsAvailable)
{
	if (Str.empty())
		return;

	if (!CellsAvailable)
	{
		Str.clear();
		return;
	}

	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
		if (CharsConsumed == Str.size())
			return;
	}

	string_view Prefix, CurrentDots;

	{
		size_t DotsCharsConsumed{}, CellsConsumedByDots{};
		chars_to_cells(Dots, DotsCharsConsumed, CellsAvailable, CellsConsumedByDots);
		CurrentDots = Dots.substr(0, DotsCharsConsumed);
		CellsAvailable -= CellsConsumedByDots;
	}

	if (CellsAvailable)
	{
		Prefix = string_view(Str);
		size_t PrefixCharsConsumed{}, CellsConsumedByPrefix{};
		chars_to_cells(Prefix, PrefixCharsConsumed, CellsAvailable, CellsConsumedByPrefix);
		Prefix = Prefix.substr(0, PrefixCharsConsumed);
	}

	Str.replace(Prefix.size(), Str.size() - Prefix.size(), CurrentDots);
}

string truncate_right(string Str, size_t const CellsAvailable)
{
	inplace::truncate_right(Str, CellsAvailable);
	return Str;
}

string truncate_right(string_view const Str, size_t const CellsAvailable)
{
	return truncate_right(string(Str), CellsAvailable);
}

wchar_t* legacy::truncate_left(wchar_t *Str, int MaxLength)
{
	return legacy_operation(Str, MaxLength, [](std::span<wchar_t> const StrParam, size_t const MaxLengthParam, string_view const CurrentDots)
	{
		const auto Iterator = copy_string(CurrentDots, StrParam.data());

		const auto StrEnd = StrParam.end();
		const auto StrBegin = StrEnd - MaxLengthParam + CurrentDots.size();

		*std::copy(StrBegin, StrEnd, Iterator) = {};
	});
}

void inplace::truncate_left(string& Str, size_t CellsAvailable)
{
	if (Str.empty())
		return;

	if (!CellsAvailable)
	{
		Str.clear();
		return;
	}

	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
		if (CharsConsumed == Str.size())
			return;
	}

	string_view CurrentDots, Suffix;

	{
		size_t DotsCharsConsumed{}, CellsConsumedByDots{};
		chars_to_cells(Dots, DotsCharsConsumed, CellsAvailable, CellsConsumedByDots);
		CurrentDots = Dots.substr(0, DotsCharsConsumed);
		CellsAvailable -= CellsConsumedByDots;
	}

	if (CellsAvailable)
	{
		Suffix = string_view(Str);
		for (;;)
		{
			size_t SuffixCharsConsumed{}, CellsConsumedBySuffix{};
			chars_to_cells(Suffix, SuffixCharsConsumed, CellsAvailable, CellsConsumedBySuffix);
			if (SuffixCharsConsumed == Suffix.size())
				break;

			Suffix.remove_prefix(is_valid_surrogate_pair(Suffix)? 2 : 1);
		}
	}

	Str.replace(0, Str.size() - Suffix.size(), CurrentDots);
}

string truncate_left(string Str, size_t const CellsAvailable)
{
	inplace::truncate_left(Str, CellsAvailable);
	return Str;
}

string truncate_left(string_view const Str, size_t const CellsAvailable)
{
	return truncate_left(string(Str), CellsAvailable);
}

void inplace::truncate_center(string& Str, size_t CellsAvailable)
{
	if (Str.empty())
		return;

	if (!CellsAvailable)
	{
		Str.clear();
		return;
	}

	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
		if (CharsConsumed == Str.size())
			return;
	}

	string_view Prefix, CurrentDots, Suffix;

	{
		size_t DotsCharsConsumed{}, CellsConsumedByDots{};
		chars_to_cells(Dots, DotsCharsConsumed, CellsAvailable, CellsConsumedByDots);
		CurrentDots = Dots.substr(0, DotsCharsConsumed);
		CellsAvailable -= CellsConsumedByDots;
	}

	if (CellsAvailable)
	{
		Prefix = string_view(Str);
		size_t PrefixCharsConsumed{}, CellsConsumedByPrefix{};
		chars_to_cells(Prefix, PrefixCharsConsumed, CellsAvailable / 2, CellsConsumedByPrefix);
		CellsAvailable -= CellsConsumedByPrefix;
		Prefix = Prefix.substr(0, PrefixCharsConsumed);

		if (CellsAvailable)
		{
			Suffix = string_view(Str).substr(PrefixCharsConsumed);
			for (;;)
			{
				size_t SuffixCharsConsumed{}, CellsConsumedBySuffix{};
				chars_to_cells(Suffix, SuffixCharsConsumed, CellsAvailable, CellsConsumedBySuffix);
				if (SuffixCharsConsumed == Suffix.size())
					break;

				Suffix.remove_prefix(is_valid_surrogate_pair(Suffix)? 2 : 1);
			}
		}
	}

	Str.replace(Prefix.size(), Str.size() - Prefix.size() - Suffix.size(), CurrentDots);
}

string truncate_center(string Str, size_t const CellsAvailable)
{
	inplace::truncate_center(Str, CellsAvailable);
	return Str;
}

string truncate_center(string_view const Str, size_t const CellsAvailable)
{
	return truncate_center(string(Str), CellsAvailable);
}

static auto StartOffset(string_view const Str)
{
	size_t DirOffset = 0;
	ParsePath(Str, &DirOffset);
	return DirOffset;
}

wchar_t* legacy::truncate_path(wchar_t*Str, int MaxLength)
{
	return legacy_operation(Str, MaxLength, [](std::span<wchar_t> const StrParam, size_t const MaxLengthParam, string_view const CurrentDots)
	{
		const auto Offset = std::min(StartOffset(StrParam.data()), MaxLengthParam - CurrentDots.size());

		const auto Iterator = copy_string(CurrentDots, StrParam.data() + Offset);

		const auto StrEnd = StrParam.end();
		const auto StrBegin = StrEnd - MaxLengthParam + CurrentDots.size() + Offset;

		*std::copy(StrBegin, StrEnd, Iterator) = {};
	});
}

void inplace::truncate_path(string& Str, size_t CellsAvailable)
{
	if (Str.empty())
		return;

	if (!CellsAvailable)
	{
		Str.clear();
		return;
	}

	{
		size_t CharsConsumed{}, CellsConsumed{};
		chars_to_cells(Str, CharsConsumed, CellsAvailable, CellsConsumed);
		if (CharsConsumed == Str.size())
			return;
	}

	string_view Prefix, CurrentDots, Suffix;

	{
		size_t DotsCharsConsumed{}, CellsConsumedByDots{};
		chars_to_cells(Dots, DotsCharsConsumed, CellsAvailable, CellsConsumedByDots);
		CurrentDots = Dots.substr(0, DotsCharsConsumed);
		CellsAvailable -= CellsConsumedByDots;
	}

	if (CellsAvailable)
	{
		Prefix = string_view(Str).substr(0, StartOffset(Str));
		size_t PrefixCharsConsumed{}, CellsConsumedByPrefix{};
		chars_to_cells(Prefix, PrefixCharsConsumed, CellsAvailable, CellsConsumedByPrefix);
		CellsAvailable -= CellsConsumedByPrefix;
		Prefix = Prefix.substr(0, PrefixCharsConsumed);

		if (CellsAvailable)
		{
			Suffix = string_view(Str).substr(PrefixCharsConsumed);
			for (;;)
			{
				size_t SuffixCharsConsumed{}, CellsConsumedBySuffix{};
				chars_to_cells(Suffix, SuffixCharsConsumed, CellsAvailable, CellsConsumedBySuffix);
				if (SuffixCharsConsumed == Suffix.size())
					break;

				Suffix.remove_prefix(is_valid_surrogate_pair(Suffix)? 2 : 1);
			}
		}
	}

	Str.replace(Prefix.size(), Str.size() - Prefix.size() - Suffix.size(), CurrentDots);
}

string truncate_path(string Str, size_t const CellsAvailable)
{
	inplace::truncate_path(Str, CellsAvailable);
	return Str;
}

string truncate_path(string_view const Str, size_t const CellsAvailable)
{
	return truncate_path(string(Str), CellsAvailable);
}

bool IsCaseMixed(const string_view Str)
{
	const auto AlphaBegin = std::ranges::find_if(Str, is_alpha);
	if (AlphaBegin == Str.cend())
		return false;

	const auto Case = is_lower(*AlphaBegin);
	return std::any_of(AlphaBegin, Str.cend(), [Case](wchar_t c){ return is_alpha(c) && is_lower(c) != Case; });
}

template<size_t multiplier>
struct units
{
	enum: unsigned long long
	{
		B = 1,
		K = B * multiplier,
		M = K * multiplier,
		G = M * multiplier,
		T = G * multiplier,
		P = T * multiplier,
		E = P * multiplier,
	};
};

using binary = units<1024>;
using decimal = units<1000>;

namespace id
{
	enum { invariant, localized };
	enum { binary, decimal };
}

static constexpr struct
{
	unsigned long long Value;
	char Symbol;
}
BytesInUnit[][2]
{
#define BD_UNIT(x) { { binary::x, *#x }, { decimal::x, *#x + ('a' - 'A') } }

	BD_UNIT(B),
	BD_UNIT(K),
	BD_UNIT(M),
	BD_UNIT(G),
	BD_UNIT(T),
	BD_UNIT(P),
	BD_UNIT(E),

#undef BD_UNIT
};

static constexpr unsigned long long PrecisionMultiplier[]
{
	  1ull,
	 10ull,
	100ull,
};

static consteval auto invariant_symbols()
{
	std::array<std::array<wchar_t, 2>, std::size(BytesInUnit)> Result;

	for (size_t i = 0; i != std::size(BytesInUnit); ++i)
	{
		Result[i][id::binary] = BytesInUnit[i][id::binary].Symbol;
		Result[i][id::decimal] = BytesInUnit[i][id::decimal].Symbol;
	}

	return Result;
}

static constinit decltype(invariant_symbols()) UnitSymbol[2]
{
	invariant_symbols()
};

void PrepareUnitStr()
{
	for (const auto i: std::views::iota(0uz, std::size(BytesInUnit)))
	{
		const auto LocalizedSymbol = msg(lng::MListBytes + i).front();
		auto& Dest = UnitSymbol[id::localized][i];
		Dest[id::binary] = upper(LocalizedSymbol);
		Dest[id::decimal] = lower(LocalizedSymbol);
	}
}

static string FileSizeToStrImpl(unsigned long long const FileSize, int const WidthWithSign, unsigned long long const ViewFlags, detail::locale const& Locale)
{
	const auto IsInvariantLocale = Locale.is_invariant();

	if (!IsInvariantLocale && !UnitSymbol[id::localized][0][0])
		PrepareUnitStr();

	const auto& Symbol = UnitSymbol[IsInvariantLocale? id::invariant : id::localized];
	const size_t Width = std::abs(WidthWithSign);
	const bool LeftAlign = WidthWithSign < 0;
	const bool UseGroupDigits = (ViewFlags & COLFLAGS_GROUPDIGITS) != 0;
	const bool UseFloatSize = (ViewFlags & COLFLAGS_FLOATSIZE) != 0;
	const bool UseCompact = (ViewFlags & COLFLAGS_ECONOMIC) != 0;
	const bool UseUnit = (ViewFlags & COLFLAGS_USE_MULTIPLIER) != 0;
	const bool ShowUnit = (ViewFlags & COLFLAGS_SHOW_MULTIPLIER) != 0;
	const bool UseBinaryUnit = (ViewFlags & COLFLAGS_THOUSAND) == 0;
	const size_t MinUnit = (ViewFlags & COLFLAGS_MULTIPLIER_MASK & ~COLFLAGS_USE_MULTIPLIER) + 1;

	constexpr auto
		log2_of_1024 = 10,
		log10_of_1000 = 3;

	constexpr std::pair
		BinaryDivider(id::binary, log2_of_1024),
		DecimalDivider(id::decimal, log10_of_1000);

	const auto& [BaseIndex, BasePower] = ViewFlags & COLFLAGS_THOUSAND? DecimalDivider : BinaryDivider;

	const auto FormatSize = [&](string&& StrSize, size_t UnitIndex)
	{
		const auto FitToWidth = [&](string Str)
		{
			if (!Width)
				return Str;

			if (Str.size() <= Width)
			{
				(LeftAlign? inplace::pad_right : inplace::pad_left)(Str, Width, L' ');
				return Str;
			}

			LeftAlign?
				inplace::cut_right(Str, Width - 1) :
				inplace::cut_left(Str, Width - 1);

			Str.insert(LeftAlign? Str.end() : Str.begin(), L'…');
			return Str;
		};

		if (!UnitIndex && !ShowUnit)
			return FitToWidth(std::move(StrSize));

		return FitToWidth(concat(StrSize, UseCompact? L""sv : L" "sv, Symbol[UnitIndex][UseBinaryUnit? id::binary : id::decimal]));
	};

	if (UseFloatSize)
	{
		const auto Numerator = FileSize? (ViewFlags & COLFLAGS_THOUSAND)? std::log10(FileSize) : std::log2(FileSize) : 0;
		const size_t UnitIndex = Numerator / BasePower;

		string Str;

		if (!UnitIndex)
		{
			Str = str(FileSize);
		}
		else
		{
			const auto Denominator = BytesInUnit[UnitIndex][BaseIndex].Value;
			const auto RawIntegral = FileSize / Denominator;
			const auto RawFractional = static_cast<double>(FileSize % Denominator) / static_cast<double>(Denominator);

			size_t NumDigits = RawIntegral < 10? 2 : RawIntegral < 100? 1 : 0;

			int IntegralPart, FractionalPart;

			for (;;)
			{
				const auto Multiplier = PrecisionMultiplier[NumDigits];
				const auto FractionalDigits = RawFractional * static_cast<double>(Multiplier);
				const auto RoundedFractionalDigits = static_cast<unsigned>(std::round(FractionalDigits));

				if (RoundedFractionalDigits == Multiplier)
				{
					IntegralPart = RawIntegral + 1;
					FractionalPart = 0;
				}
				else
				{
					IntegralPart = RawIntegral;
					FractionalPart = RoundedFractionalDigits;
				}

				const auto IntegralPartLength = IntegralPart < 10? 1uz : IntegralPart < 100? 2 : 3;

				NumDigits = std::min(NumDigits, 3 - IntegralPartLength);

				const auto SpaceRequired = IntegralPartLength + (NumDigits != 0) + NumDigits + !UseCompact + 1;

				if (Width && Width < SpaceRequired && NumDigits)
				{
					auto NumDigitsWithSeparator = NumDigits + 1;
					if (const auto Overflow = SpaceRequired - Width; Overflow <= NumDigitsWithSeparator)
					{
						NumDigitsWithSeparator -= Overflow;
						NumDigits = NumDigitsWithSeparator? NumDigitsWithSeparator - 1 : 0;

						if (NumDigits)
							continue;
					}
				}

				break;
			}

			Str = NumDigits?
				concat(str(IntegralPart), Locale.decimal_separator(), pad_left(str(FractionalPart), NumDigits, L'0')) :
				str(static_cast<unsigned long long>(std::round(static_cast<double>(RawIntegral) + RawFractional)));
		}

		return FormatSize(std::move(Str), UnitIndex);
	}

	const auto ToStr = [&](auto Size)
	{
		return UseGroupDigits? GroupDigitsImpl(Size, Locale) : str(Size);
	};

	size_t UnitIndex = 0;
	auto Str = ToStr(FileSize);

	const auto SuffixSize = (ShowUnit || (Width && Str.size() > Width))? UseCompact? 1u : 2u : 0u;

	const auto MaxNumberWidth = Width > SuffixSize? Width - SuffixSize : 0;

	while (UnitIndex != std::size(BytesInUnit) - 1 && ((UseUnit && UnitIndex < MinUnit) || (Width && Str.size() > MaxNumberWidth)))
	{
		const auto Denominator = BytesInUnit[UnitIndex + 1][BaseIndex].Value;
		const auto IntegralPart = FileSize / Denominator;
		const auto FractionalPart = static_cast<double>(FileSize % Denominator) / static_cast<double>(Denominator);

		if (const auto SizeInUnits = IntegralPart + static_cast<unsigned long long>(std::round(FractionalPart)))
		{
			++UnitIndex;
			Str = ToStr(SizeInUnits);
		}
		else
			break;
	}

	return FormatSize(std::move(Str), UnitIndex);
}

string FileSizeToStr(unsigned long long FileSize, int WidthWithSign, unsigned long long ViewFlags)
{
	return FileSizeToStrImpl(FileSize, WidthWithSign, ViewFlags, locale);
}

string FileSizeToStrInvariant(unsigned long long FileSize, int WidthWithSign, unsigned long long ViewFlags)
{
	return FileSizeToStrImpl(FileSize, WidthWithSign, ViewFlags, invariant_locale());
}

// Заменить в строке Str Count вхождений подстроки FindStr на подстроку ReplStr
// Если Count == npos - заменять "до полной победы"
bool ReplaceStrings(string& strStr, string_view FindStr, string_view ReplStr, const bool IgnoreCase, size_t Count)
{
	if (strStr.empty() || FindStr.empty() || !Count)
		return false;

	string FindCopy, ReplaceCopy;

	if (Count != 1 && within(strStr, FindStr))
	{
		FindCopy = FindStr;
		FindStr = FindCopy;
	}

	if (Count != 1 && within(strStr, ReplStr))
	{
		ReplaceCopy = ReplStr;
		ReplStr = ReplaceCopy;
	}

	size_t replaced = 0;
	size_t StartPos = 0;

	while ((StartPos = IgnoreCase?
		find_icase(strStr, FindStr, StartPos) :
		strStr.find(FindStr, StartPos)
		) != strStr.npos)
	{
		strStr.replace(StartPos, FindStr.size(), ReplStr);
		StartPos += ReplStr.size();
		++replaced;

		if (replaced == Count)
			break;
	}

	return replaced != 0;
}

void remove_duplicates(string& Str, wchar_t const Char, bool const IgnoreCase)
{
	const auto Removed = IgnoreCase?
		std::ranges::unique(Str, [Char, Eq = string_comparer_icase{}](wchar_t const First, wchar_t const Second){ return Eq(First, Char) && Eq(Second, Char); }) :
		std::ranges::unique(Str, [Char](wchar_t const First, wchar_t const Second){ return First == Char && Second == Char; });

	Str.resize(Str.size() - Removed.size());
}

bool wrapped_text::get(bool Reset, string_view& Value) const
{
	// TODO: implement in terms of enum_lines to support all kinds of EOLs?

	if (Reset)
		m_Tail = m_Str;

	if (m_Tail.empty())
		return false;

	const auto LineBreaks = L"\n"sv;
	const auto WordSpaceBreaks = L" "sv;
	const auto WordOtherBreaks = L",-"sv; // TODO: Opt.WordDiv?

	const auto advance = [&](size_t TokenEnd, size_t SeparatorSize)
	{
		if (TokenEnd == string::npos)
			TokenEnd = visual_pos_to_string_pos(m_Tail, m_Width, 1);

		Value = m_Tail.substr(0, TokenEnd);
		m_Tail.remove_prefix(TokenEnd + SeparatorSize);
		return true;
	};

	// Try to take a line, drop line breaks
	auto Piece = m_Tail.substr(0, m_Tail.find_first_of(LineBreaks));
	auto BreaksSize = 1;

	if (Piece.size() == m_Tail.size())
		BreaksSize = 0;

	if (visual_string_length(Piece) <= m_Width)
		return advance(Piece.size(), BreaksSize);

	// Try to take some words, drop spaces
	Piece = m_Tail.substr(0 ,m_Tail.find_last_of(WordSpaceBreaks, m_Width));
	BreaksSize = 1;

	if (Piece.size() == m_Tail.size())
		BreaksSize = 0;

	if (visual_string_length(Piece) <= m_Width)
		return advance(Piece.size(), BreaksSize);

	// Try to take some words, keep separators
	Piece = m_Tail.substr(0, m_Tail.find_last_of(WordOtherBreaks, m_Width));
	BreaksSize = 1;

	if (Piece.size() == m_Tail.size())
		BreaksSize = 0;

	if (visual_string_length(Piece) + BreaksSize <= m_Width)
		return advance(Piece.size() + BreaksSize, 0);

	// Take a part of the word
	return advance(string::npos, 0);
}

size_t wrapped_text::width() const
{
	return visual_string_length(m_Tail);
}

bool FindWordInString(string_view const Str, size_t CurPos, size_t& Begin, size_t& End, string_view const WordDiv0)
{
	if (Str.empty() || CurPos > Str.size())
		return false;

	const auto WordDiv = concat(WordDiv0, GetBlanks(), GetEols());

	if (!CurPos)
	{
		Begin = 0;
	}
	else
	{
		Begin = Str.find_last_of(WordDiv, CurPos - 1);
		Begin = Begin == string::npos? 0 : Begin + 1;
	}

	if (CurPos == Str.size())
	{
		End = CurPos;
	}
	else
	{
		End = Str.find_first_of(WordDiv, CurPos);
		if (End == string::npos)
		{
			End = Str.size();
		}
	}

	if (Begin == End)
	{
		// Go deeper and find one-character words even if they are in WordDiv, e.g. {}()<>,.= etc. (except whitespace)
		if (Begin == Str.size())
		{
			if (!std::iswspace(Str[Begin - 1]))
				--Begin;
		}
		else
		{
			if (!std::iswspace(Str[Begin]))
			{
				++End;
			}
			else
			{
				if (Begin && !std::iswspace(Str[Begin - 1]))
					--Begin;
			}
		}
	}

	return Begin != End;
}

bool CheckFileSizeStringFormat(string_view const FileSizeStr)
{
	// <Number>[Suffix]
	const auto Iterator = std::ranges::find_if_not(FileSizeStr, std::iswdigit);
	if (Iterator == FileSizeStr.cbegin())
		return false;

	if (Iterator == FileSizeStr.cend())
		return true;

	if (Iterator + 1 != FileSizeStr.cend())
		return false;

	return L"BbKkMmGgTtPpEe"sv.contains(*Iterator);
}

unsigned long long ConvertFileSizeString(string_view const FileSizeStr)
{
	if (!CheckFileSizeStringFormat(FileSizeStr))
		return 0;

	const auto n = from_string<unsigned long long>(FileSizeStr);

	// We are aware that this mess exists:
	// https://en.wikipedia.org/wiki/Binary_prefix
	// https://en.wikipedia.org/wiki/SI_prefix

	// We use uppercase for binary prefixes and lowercase for decimal.
	// It may be technically incorrect, but at least it's consistent.

	switch (FileSizeStr.back())
	{
		case L'K': return n * binary::K;   // Ki kibi 1024^1
		case L'M': return n * binary::M;   // Mi mebi 1024^2
		case L'G': return n * binary::G;   // Gi gibi 1024^3
		case L'T': return n * binary::T;   // Ti tebi 1024^4
		case L'P': return n * binary::P;   // Pi pebi 1024^5
		case L'E': return n * binary::E;   // Ei exbi 1024^6

		case L'k': return n * decimal::K;  // k kilo 10^3
		case L'm': return n * decimal::M;  // M mega 10^6
		case L'g': return n * decimal::G;  // G giga 10^9
		case L't': return n * decimal::T;  // T tera 10^12
		case L'p': return n * decimal::P;  // P peta 10^15
		case L'e': return n * decimal::E;  // E exa  10^18

		default:   return n;
	}
}

string ReplaceBrackets(
	string_view const Str,
	string_view const MatchData,
	std::span<RegExpMatch const> Match,
	unordered_string_map<size_t> const& NamedGroups
)
{
	string result;

	for (size_t i = 0, length = Str.size(); i < length; ++i)
	{
		const auto CurrentChar = Str[i];

		if (CurrentChar != L'$' || i + 1 >= length)
		{
			result.push_back(CurrentChar);
			continue;
		}

		auto NextPos = i;
		string_view Replacement;

		if (const auto NextChar = Str[i+1], NextNextChar = i+2 >= length ? L'\0' : Str[i+2]; std::iswdigit(NextChar)) // $<digit>
		{
			// 0, 1, 2, ...
			size_t NumberEnd;
			const auto GroupNumber = from_string<size_t>(Str.substr(i + 1), &NumberEnd);
			if (GroupNumber >= Match.size())
				throw far_known_exception(far::format(L"Invalid group number: {}"sv, GroupNumber));

			Replacement = get_match(MatchData, Match[GroupNumber]);
			NextPos += NumberEnd;
		}
		else if (NextChar == L'{' || (NextChar == L'+' && NextNextChar == L'{')) // ${... or $+{...
		{
			// {some text}
			const auto off = i + (NextChar == L'+' ? 3 : 2);
			if (const auto NameEnd = Str.find(L'}', off); NameEnd != Str.npos)
			{
				const auto Name = Str.substr(off, NameEnd - off);

				auto GroupNumber = MAXSIZE_T;
				const auto GroupIterator = NamedGroups.find(Name);
				if (GroupIterator != NamedGroups.cend())
				{
					if (GroupIterator->second < Match.size())
					{
						GroupNumber = GroupIterator->second; // group name found
					}
				}
				else if (iswdigit(Str[i+2])) // ${<digit>...
				{
					size_t NumberEnd;
					const auto group_number = from_string<size_t>(Str.substr(i + 2), &NumberEnd);
					if (i + 2 + NumberEnd == NameEnd)
					{
						if (group_number >= Match.size())
							throw far_known_exception(far::format(L"Invalid group number: {}"sv, group_number));
						else
							GroupNumber = group_number;
					}
				}

				if (GroupNumber == MAXSIZE_T)
				{
					throw far_known_exception(far::format(L"Invalid group name: {}"sv, Name));
				}

				Replacement = get_match(MatchData, Match[GroupNumber]);
				NextPos = NameEnd;
			}
		}
		else if (NextChar == L'$') // $$
		{
			NextPos = ++i;
		}

		if (NextPos != i)
		{
			i = NextPos;
			result += Replacement;
		}
		else
		{
			result += CurrentChar;
		}
	}

	return result;
}

namespace
{
	bool CanContainWholeWord(string_view const Haystack, size_t const Offset, size_t const NeedleSize, string_view const WordDiv)
	{
		assert(Offset <= Haystack.size());

		const auto SpaceOrWordDiv = [&WordDiv](wchar_t Ch)
		{
			return std::iswspace(Ch) || WordDiv.contains(Ch);
		};

		if (Offset && !SpaceOrWordDiv(Haystack[Offset - 1]))
			return false;

		if (Offset + NeedleSize > Haystack.size())
			return false;

		if (Offset + NeedleSize < Haystack.size() && !SpaceOrWordDiv(Haystack[Offset + NeedleSize]))
			return false;

		return true;
	}

	bool SearchStringRegex(
		string_view const Source,
		const RegExp& re,
		regex_match& Match,
		intptr_t Position,
		search_replace_string_options const options,
		string& ReplaceStr,
		int& CurPos,
		int& SearchLength,
		string_view WordDiv)
	{
		if (!options.Reverse)
		{
			auto CurrentPosition = Position;

			do
			{
				if (!re.SearchEx(Source, CurrentPosition, Match))
					return false;

				if (options.WholeWords && !CanContainWholeWord(Source, Match.Matches[0].start, Match.Matches[0].end - Match.Matches[0].start, WordDiv))
				{
					++CurrentPosition;
					continue;
				}

				ReplaceStr = ReplaceBrackets(ReplaceStr, Source, Match.Matches, re.GetNamedGroups());
				CurPos = Match.Matches[0].start;
				SearchLength = Match.Matches[0].end - Match.Matches[0].start;
				return true;
			}
			while (static_cast<size_t>(CurrentPosition) != Source.size());
			return false;
		}

		bool found = false;
		intptr_t pos = 0;

		regex_match FoundMatch;

		while (re.SearchEx(Source, pos, Match))
		{
			const auto MatchStart = static_cast<intptr_t>(Match.Matches[0].start);
			const auto MatchEnd = static_cast<intptr_t>(Match.Matches[0].end);

			if (MatchStart > Position)
				break;

			if (options.WholeWords && !CanContainWholeWord(Source, Match.Matches[0].start, Match.Matches[0].end - Match.Matches[0].start, WordDiv))
			{
				pos = MatchStart + 1;
				continue;
			}

			found = true;
			FoundMatch.Matches = std::move(Match.Matches);
			pos = (MatchEnd > MatchStart) ? MatchEnd : MatchStart + 1;
		}

		if (found)
		{
			ReplaceStr = ReplaceBrackets(ReplaceStr, Source, FoundMatch.Matches, re.GetNamedGroups());
			CurPos = FoundMatch.Matches[0].start;
			SearchLength = FoundMatch.Matches[0].end - FoundMatch.Matches[0].start;

		}

		return found;
	}
}

bool SearchString(
	string_view const Haystack,
	string_view const Needle,
	i_searcher const& NeedleSearcher,
	const RegExp& re,
	regex_match& Match,
	int& CurPos,
	search_replace_string_options const options,
	int& SearchLength,
	string_view WordDiv)
{
	string Dummy;
	return SearchAndReplaceString(
		Haystack,
		Needle,
		NeedleSearcher,
		re,
		Match,
		Dummy,
		CurPos,
		options,
		SearchLength,
		WordDiv
	);
}

bool SearchAndReplaceString(
	string_view const Haystack,
	string_view const Needle,
	i_searcher const& NeedleSearcher,
	const RegExp& re,
	regex_match& Match,
	string& ReplaceStr,
	int& CurPos,
	search_replace_string_options const options,
	int& SearchLength,
	string_view WordDiv)
{
	SearchLength = 0;

	if (WordDiv.empty())
		WordDiv = Global->Opt->strWordDiv;

	if (!options.Regex && options.PreserveStyle && PreserveStyleReplaceString(Haystack, Needle, ReplaceStr, CurPos, options, WordDiv, SearchLength))
		return true;

	if (Needle.empty())
		return true;

	auto Position = CurPos;
	const auto HaystackSize = static_cast<int>(Haystack.size());

	if (options.Regex)
	{
		if (options.Reverse)
			Position = std::min(Position, HaystackSize);

		if (Position < 0 || Position > HaystackSize)
			return false;

		return SearchStringRegex(Haystack, re, Match, Position, options, ReplaceStr, CurPos, SearchLength, WordDiv);
	}

	if (options.Reverse)
	{
		Position = std::min(Position - 1, HaystackSize - 1);

		if (Position < 0)
			return false;
	}

	if (Position >= HaystackSize)
		return false;

	auto Where = options.Reverse?
		Haystack.substr(0, Position + 1) :
		Haystack.substr(Position);

	const auto Next = [&](size_t const Offset)
	{
		Where = options.Reverse?
			Where.substr(0, Offset > 0? Offset - 1 : 0) :
			Where.substr(Offset + 1);
	};

	while (!Where.empty())
	{
		const auto FoundPosition = NeedleSearcher.find_in(Where, options.Reverse);
		if (!FoundPosition)
			return false;

		const auto [FoundOffset, FoundSize] = *FoundPosition;

		const auto AbsoluteOffset = options.Reverse? FoundOffset : Haystack.size() - Where.size() + FoundOffset;

		if (options.WholeWords && !CanContainWholeWord(Haystack, AbsoluteOffset, FoundSize, WordDiv))
		{
			Next(FoundOffset);
			continue;
		}

		CurPos = static_cast<int>(AbsoluteOffset);
		SearchLength = static_cast<int>(FoundSize);

		// В случае PreserveStyle: если не получилось сделать замену c помощью PreserveStyleReplaceString,
		// то хотя бы сохранить регистр первой буквы.
		if (options.PreserveStyle && !ReplaceStr.empty() && is_alpha(ReplaceStr.front()) && is_alpha(Haystack[CurPos]))
		{
			if (is_upper(Haystack[CurPos]))
				inplace::upper(ReplaceStr.front());
			else if (is_lower(Haystack[CurPos]))
				inplace::lower(ReplaceStr.front());
		}

		return true;
	}

	return false;
}

char IntToHex(int h)
{
	if (h > 0xF)
		throw far_fatal_exception(L"Not a hex char"sv);
	if (h >= 0xA)
		return 'A' + h - 0xA;
	return '0' + h;
}

int HexToInt(char h)
{
	if (h >= 'a' && h <= 'f')
		return h - 'a' + 0xA;

	if (h >= 'A' && h <= 'F')
		return h - 'A' + 0xA;

	if (std::isdigit(h))
		return h - '0';

	throw far_fatal_exception(L"Not a hex char"sv);
}

string BlobToHexString(bytes_view const Blob, wchar_t Separator)
{
	string Hex;

	Hex.reserve(Blob.size() * (Separator? 3 : 2));

	for (const auto& i: Blob)
	{
		Hex.push_back(IntToHex((std::to_integer<int>(i) & 0xF0) >> 4));
		Hex.push_back(IntToHex(std::to_integer<int>(i) & 0x0F));
		if (Separator)
		{
			Hex.push_back(Separator);
		}
	}

	if (Separator && !Hex.empty())
	{
		Hex.pop_back();
	}
	return Hex;
}

bytes HexStringToBlob(const string_view Hex, const wchar_t Separator)
{
	// Size shall be either 3 * N + 2 or even
	if (!Hex.empty() && (Separator? Hex.size() % 3 != 2 : Hex.size() & 1))
		throw far_fatal_exception(L"Incomplete hex string"sv);

	const auto SeparatorSize = Separator? 1 : 0;
	const auto StepSize = 2 + SeparatorSize;
	const auto AlignedSize = Hex.size() + SeparatorSize;
	const auto BlobSize = AlignedSize / StepSize;

	if (!BlobSize)
		return {};

	bytes Blob;
	Blob.reserve(BlobSize);
	for (size_t i = 0; i != AlignedSize; i += StepSize)
	{
		Blob.push_back(static_cast<std::byte>(HexToInt(Hex[i]) << 4 | HexToInt(Hex[i + 1])));
	}

	return Blob;
}

string ExtractHexString(string_view const HexString)
{
	const auto Trimmed = trim_right(HexString);
	string Result;
	Result.reserve((Trimmed.size() + 2) / 3 * 2);
	// TODO: Fix these and trailing spaces in Dialog class?
	std::ranges::remove_copy(Trimmed, std::back_inserter(Result), L' ');
	if (Result.size() & 1)
	{
		// Odd length - hex string is not valid.
		// This is a UI helper, so we don't want to throw.
		// Fixing it gracefully and in 1.7x compatible way:
		// "12 34 5" -> "12 34 05"
		Result.insert(Result.end() - 1, L'0');
	}
	return Result;
}

string ConvertHexString(string_view const From, uintptr_t Codepage, bool FromHex)
{
	const auto CompatibleCp = IsVirtualCodePage(Codepage)? encoding::codepage::real_ansi() : Codepage;
	if (FromHex)
	{
		const auto Blob = HexStringToBlob(ExtractHexString(From), 0);
		return encoding::get_chars(CompatibleCp, Blob);
	}
	else
	{
		const auto Blob = encoding::get_bytes(CompatibleCp, From);
		return BlobToHexString(view_bytes(Blob), 0);
	}
}

string BytesToString(bytes_view const Bytes, uintptr_t const Codepage)
{
	return encoding::get_chars(IsVirtualCodePage(Codepage)? encoding::codepage::real_ansi() : Codepage, Bytes);
}

string HexMask(size_t ByteCount)
{
	assert(ByteCount);

	string Result(ByteCount * 3 - 1, L'H');
	for (size_t i{ 2 }; i < Result.size(); i += 3)
	{
		Result[i] = L' '; // "HH HH ... HH"
	}
	return Result;
}

// dest и src НЕ ДОЛЖНЫ пересекаться
template<typename T>
static void xncpy(T* dest, const T* src, size_t DestSize)
{
	assert(src);
	assert(dest);
	assert(DestSize);

	while (DestSize > 1 && (*dest++ = *src++) != 0)
	{
		DestSize--;
	}

	*dest = 0;
}

void xstrncpy(char* dest, const char* src, size_t DestSize)
{
	return xncpy(dest, src, DestSize);
}

void xwcsncpy(wchar_t* dest, const wchar_t* src, size_t DestSize)
{
	return xncpy(dest, src, DestSize);
}

#ifdef ENABLE_TESTS

#include "testing.hpp"

TEST_CASE("GroupDigits")
{
	static const struct
	{
		unsigned long long Value;
		string_view Result;
	}
	Tests[]
	{
		{         1,         L"1"sv },
		{        10,        L"10"sv },
		{       100,       L"100"sv },
		{     1'000,     L"1,000"sv },
		{    10'000,    L"10,000"sv },
		{   100'000,   L"100,000"sv },
		{ 1'000'000, L"1,000,000"sv },
	};

	const auto& Locale = invariant_locale();

	for (const auto& i: Tests)
	{
		REQUIRE(GroupDigitsImpl(i.Value, Locale) == i.Result);
	}
}

TEST_CASE("InsertRegexpQuote")
{
	static const struct
	{
		string_view Str, Result;
	}
	Tests[]
	{
		{},
		{ L"/"sv,         L"/"sv },
		{ L"//"sv,        L"//"sv },
		{ L"///"sv,       L"///"sv },
		{ L"test"sv,      L"/test/"sv },
		{ L"/test/i"sv,   L"/test/i"sv },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(InsertRegexpQuote(string(i.Str)) == i.Result);
	}
}

TEST_CASE("QuoteSpaceOnly")
{
	static const struct
	{
		string_view Str, Result;
	}
	Tests[]
	{
		{},
		{ L"!"sv,         L"!"sv },
		{ L" ["sv,        L"\" [\""sv },
		{ L"] "sv,        L"\"] \""sv },
		{ L"[ ]"sv,       L"\"[ ]\""sv },
		{ L" | "sv,       L"\" | \""sv },
		{ L"\""sv,        L"\""sv },
		{ L"\"<"sv,       L"\"<"sv },
		{ L"\"< "sv,      L"\"< \""sv },
		{ L">\""sv,       L">\""sv },
		{ L" >\""sv,      L"\" >\""sv },
	};

	for (const auto& i: Tests)
	{
		wchar_t Buffer[256];
		assert(i.Str.size() < std::size(Buffer));

		*std::ranges::copy(i.Str, Buffer).out = L'\0';
		REQUIRE(legacy::QuoteSpaceOnly(Buffer) == i.Result);
	}
}

namespace test_units
{
	constexpr uint64_t
		K = binary::K,
		M = binary::M,
		G = binary::G,
		T = binary::T,
		P = binary::P,
		E = binary::E,

		k = decimal::K,
		m = decimal::M,
		g = decimal::G,
		t = decimal::T,
		p = decimal::P,
		e = decimal::E;
}

TEST_CASE("ConvertFileSizeString")
{
	using namespace test_units;

	static const struct
	{
		string_view Src;
		uint64_t Result;
	}
	Tests[]
	{
		{ {},           0     },
		{ L"Beep"sv,    0     },
		{ L"a32K"sv,    0     },
		{ L"32K+"sv,    0     },
		{ L"0"sv,       0     },
		{ L"1"sv,       1     },
		{ L"32K"sv,    32 * K },
		{ L"32k"sv,    32 * k },
		{ L"640K"sv,  640 * K },
		{ L"640k"sv,  640 * k },
		{ L"1M"sv,      1 * M },
		{ L"1m"sv,      1 * m },
		{ L"345M"sv,  345 * M },
		{ L"345m"sv,  345 * m },
		{ L"2G"sv,      2 * G },
		{ L"2g"sv,      2 * g },
		{ L"3T"sv,      3 * T },
		{ L"3t"sv,      3 * t },
		{ L"42P"sv,    42 * P },
		{ L"42p"sv,    42 * p },
		{ L"1E"sv,      1 * E },
		{ L"1e"sv,      1 * e },
		{ L"18E"sv,    18 * E },
		{ L"18e"sv,    18 * e },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(i.Result == ConvertFileSizeString(i.Src));
	}
}

TEST_CASE("ReplaceBrackets")
{
	static const struct
	{
		string_view Str, Replace, Result;
		std::initializer_list<RegExpMatch> Match;
		std::initializer_list<std::pair<string_view, size_t>> NamedGroups;
		string_view Exception;
	}
	Tests[]
	{
		{},
		{ L"dorime"sv },
		{ L"meow"sv, L"${a }$cat$"sv, {}, {}, {}, L"Invalid group name"sv },
		{ L"Ni!"sv, L"$0$0$0"sv, L"Ni!Ni!Ni!"sv, { { 0, 3 } } },
		{ L"pe"sv, L"$$$0$0$$"sv, L"$pepe$"sv, { { 0, 2} } },
		{ L"Fus Ro Dah"sv, L"$3-${first}-$2-$1-${oops$"sv, L"Dah-Fus-Ro-Fus-${oops$"sv, { { 0, 10 }, { 0, 3 }, { 4, 6 }, { 7, 10 } }, { { L"first"sv, 1 } } },
		{ L"foobar"sv, L"${name2}-${name1}"sv, L"-foo"sv, { { 0, 3 }, { 0, 3 }, { 3, 3 } }, { { L"name1"sv, 1 }, { L"name2"sv, 2 } } },
	};

	const auto Matcher = [](string_view const Message)
	{
		return generic_exception_matcher([=](std::any const& e)
		{
			return std::any_cast<far_exception const&>(e).message().contains(Message);
		});
	};

	unordered_string_map<size_t> NamedGroups;

	for (const auto& i: Tests)
	{
		NamedGroups.clear();
		for (const auto& [k, v]: i.NamedGroups)
		{
			NamedGroups.emplace(k, v);
		}

		if (i.Exception.empty())
			REQUIRE(i.Result == ReplaceBrackets(i.Replace, i.Str, i.Match, NamedGroups));
		else
			REQUIRE_THROWS_MATCHES(ReplaceBrackets(i.Replace, i.Str, i.Match, NamedGroups), far_exception, Matcher(i.Exception));
	}
}

TEST_CASE("CanContainWholeWord")
{
	static const struct
	{
		string_view Haystack;
		std::initializer_list<std::initializer_list<int>> Table;
	}
	Tests[]
	{
		{
			{},
			{
				{ 1, 0 },
			}
		},
		{
			L" "sv,
			{
				{ 1, 1 },
				{ 1, 0 },
			}
		},
		{
			L"a"sv,
			{
				{ 0, 1 },
				{ 0, 0 },
			}
		},
		{
			L"ab"sv,
			{
				{ 0, 0, 1, 0 },
				{ 0, 0, 0 },
				{ 0, 0 },
			}
		},
		{
			L" ab "sv,
			{
				{ 1, 0, 0, 1, 1, 0 },
				{ 0, 0, 1, 1, 0 },
				{ 0, 0, 0, 0 },
				{ 0, 0, 0 },
				{ 1, 0 },
			}
		}
	};

	const auto WordDiv = L" "sv;

	for (const auto& i: Tests)
	{
		for (const auto& Row: i.Table)
		{
			for (const auto& Cell: Row)
			{
				REQUIRE(!!Cell == CanContainWholeWord(i.Haystack, &Row - i.Table.begin(), &Cell - Row.begin(), WordDiv));
			}
		}
	}
}

#define DEFINE_LITERAL(U) \
[[maybe_unused]] static consteval auto operator ""_##U(unsigned long long const Value) { return Value * test_units::U; } \
[[maybe_unused]] static consteval auto operator ""_##U(long double const Value)        { return static_cast<unsigned long long>(Value * test_units::U); }

DEFINE_LITERAL(K)
DEFINE_LITERAL(M)
DEFINE_LITERAL(G)
DEFINE_LITERAL(T)
DEFINE_LITERAL(P)
DEFINE_LITERAL(E)

DEFINE_LITERAL(k)
DEFINE_LITERAL(m)
DEFINE_LITERAL(g)
DEFINE_LITERAL(t)
DEFINE_LITERAL(p)
DEFINE_LITERAL(e)

#undef DEFINE_LITERAL

TEST_CASE("FileSizeToStrInvariant")
{
	const auto max = std::numeric_limits<uint64_t>::max();

	const struct
	{
		unsigned long long Size;
		string_view ResultBinary, ResultDecimal;
		int Width;
		unsigned long long Flags;
	}
	Tests[]
	{
		{    0,       L"0"sv,        L"0"sv,          0, 0 },
		{    0,       L"0 B"sv,      L"0 b"sv,        0, COLFLAGS_SHOW_MULTIPLIER },
		{    0,       L"0 B"sv,      L"0 b"sv,        0, COLFLAGS_FLOATSIZE | COLFLAGS_SHOW_MULTIPLIER },
		{    1,       L"1"sv,        L"1"sv,          0, 0 },
		{ 1023,       L"1023"sv,     L"1023"sv,       0, 0 },
		{ 1024,       L"1024"sv,     L"1024"sv,       0, 0 },
		{ 1025,       L"1025"sv,     L"1025"sv,       0, 0 },

		{ 1024,       L"1024 "sv,    L"1024 "sv,     -5, 0 },
		{ 1024,       L"1024"sv,     L"1024"sv,      -4, 0 },
		{ 1024,       L"1 K"sv,      L"1 k"sv,       -3, 0 },
		{ 1024,       L"1…"sv,       L"1…"sv,        -2, 0 },
		{ 1024,       L"…"sv,        L"…"sv,         -1, 0 },

		{ 1024,       L"1K"sv,       L"1k"sv,        -2, COLFLAGS_ECONOMIC },

		{    0,       L"0"sv,        L"0"sv,          0, COLFLAGS_MULTIPLIER_K },
		{    1,       L"1"sv,        L"1"sv,          0, COLFLAGS_MULTIPLIER_K },
		{  511,       L"511"sv,      L"1 k"sv,        0, COLFLAGS_MULTIPLIER_K },
		{  512,       L"1 K"sv,      L"1 k"sv,        0, COLFLAGS_MULTIPLIER_K },
		{ 1023,       L"1 K"sv,      L"1 k"sv,        0, COLFLAGS_MULTIPLIER_K },
		{ 1024,       L"1 K"sv,      L"1 k"sv,        0, COLFLAGS_MULTIPLIER_K },
		{ 1025,       L"1 K"sv,      L"1 k"sv,        0, COLFLAGS_MULTIPLIER_K },

		{ 10_M,       L"10240 K"sv,  L"10486 k"sv,    0, COLFLAGS_MULTIPLIER_K },
		{ 1024_M,     L"1024 M"sv,   L"1074 m"sv,     0, COLFLAGS_MULTIPLIER_M },
		{ 400000_M,   L"391 G"sv,    L"419 g"sv,      0, COLFLAGS_MULTIPLIER_G },
		{ 4_P,        L"4096 T"sv,   L"4504 t"sv,     0, COLFLAGS_MULTIPLIER_T },
		{ 3000_T,     L"3 P"sv,      L"3 p"sv,        0, COLFLAGS_MULTIPLIER_P },
		{ max,        L"16 E"sv,     L"18 e"sv,       0, COLFLAGS_MULTIPLIER_E },

		{ 999,        L"999"sv,      L"999"sv,        0, COLFLAGS_FLOATSIZE },
		{ 1000,       L"1000"sv,     L"1.00 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1023,       L"1023"sv,     L"1.02 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1024,       L"1.00 K"sv,   L"1.02 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1536,       L"1.50 K"sv,   L"1.54 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 2042,       L"1.99 K"sv,   L"2.04 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 2043,       L"2.00 K"sv,   L"2.04 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 10_K,       L"10.0 K"sv,   L"10.2 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 10.14_K,    L"10.1 K"sv,   L"10.4 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 10.18_K,    L"10.2 K"sv,   L"10.4 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 100_K,      L"100 K"sv,    L"102 k"sv,      0, COLFLAGS_FLOATSIZE },

		{ 1_K,        L"1.00 K"sv,   L"1.02 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_k,        L"1000"sv,     L"1.00 k"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_M,        L"1.00 M"sv,   L"1.05 m"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_m,        L"977 K"sv,    L"1.00 m"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_G,        L"1.00 G"sv,   L"1.07 g"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_g,        L"954 M"sv,    L"1.00 g"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_T,        L"1.00 T"sv,   L"1.10 t"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_t,        L"931 G"sv,    L"1.00 t"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_P,        L"1.00 P"sv,   L"1.13 p"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_p,        L"909 T"sv,    L"1.00 p"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_E,        L"1.00 E"sv,   L"1.15 e"sv,     0, COLFLAGS_FLOATSIZE },
		{ 1_e,        L"888 P"sv,    L"1.00 e"sv,     0, COLFLAGS_FLOATSIZE },

		{ max,        L"16.0 E"sv,   L"18.4 e"sv,     6, COLFLAGS_FLOATSIZE },
		{ max,         L" 16 E"sv,    L" 18 e"sv,     5, COLFLAGS_FLOATSIZE },
		{ max,          L"16 E"sv,     L"18 e"sv,     4, COLFLAGS_FLOATSIZE },
		{ max,           L"… E"sv,      L"… e"sv,     3, COLFLAGS_FLOATSIZE },
		{ max,            L"…E"sv,       L"…e"sv,     2, COLFLAGS_FLOATSIZE },
		{ max,             L"…"sv,        L"…"sv,     1, COLFLAGS_FLOATSIZE },

		{ 1000000,    L" 977 K"sv,   L"1.00 m"sv,     6, COLFLAGS_FLOATSIZE },
		{ 999999,     L" 977 K"sv,   L"1000 k"sv,     6, COLFLAGS_FLOATSIZE },

		{ 99999,      L"97.7 K"sv,   L" 100 k"sv,     6, COLFLAGS_FLOATSIZE },
		{ 99999,       L" 98 K"sv,    L"100 k"sv,     5, COLFLAGS_FLOATSIZE },
		{ 99999,        L"98 K"sv,     L"…0 k"sv,     4, COLFLAGS_FLOATSIZE },
		{ 99999,         L"… K"sv,      L"… k"sv,     3, COLFLAGS_FLOATSIZE },

		{ 99999,       L"97.7K"sv,    L" 100k"sv,     5, COLFLAGS_FLOATSIZE | COLFLAGS_ECONOMIC },
		{ 99999,        L" 98K"sv,     L"100k"sv,     4, COLFLAGS_FLOATSIZE | COLFLAGS_ECONOMIC },
		{ 99999,         L"98K"sv,      L"…0k"sv,     3, COLFLAGS_FLOATSIZE | COLFLAGS_ECONOMIC },
		{ 99999,          L"…K"sv,       L"…k"sv,     2, COLFLAGS_FLOATSIZE | COLFLAGS_ECONOMIC },

		{ 9999,       L"9.76 K"sv,   L"10.0 k"sv,     6, COLFLAGS_FLOATSIZE },
		{ 9999,        L"9.8 K"sv,    L" 10 k"sv,     5, COLFLAGS_FLOATSIZE },
		{ 9999,         L"10 K"sv,     L"10 k"sv,     4, COLFLAGS_FLOATSIZE },
		{ 9999,          L"… K"sv,      L"… k"sv,     3, COLFLAGS_FLOATSIZE },

		{ 1024,       L"1.00 K"sv,   L"1.02 k"sv,     6, COLFLAGS_FLOATSIZE },
		{ 1024,        L"1.0 K"sv,    L"1.0 k"sv,     5, COLFLAGS_FLOATSIZE },
		{ 1024,         L" 1 K"sv,     L" 1 k"sv,     4, COLFLAGS_FLOATSIZE },
		{ 1024,          L"1 K"sv,      L"1 k"sv,     3, COLFLAGS_FLOATSIZE },
		{ 1024,           L"…K"sv,       L"…k"sv,     2, COLFLAGS_FLOATSIZE },

		{ 1023,       L"  1023"sv,   L"1.02 k"sv,     6, COLFLAGS_FLOATSIZE },
		{ 1023,        L" 1023"sv,    L"1.0 k"sv,     5, COLFLAGS_FLOATSIZE },
		{ 1023,         L"1023"sv,     L" 1 k"sv,     4, COLFLAGS_FLOATSIZE },
		{ 1023,          L"…23"sv,      L"1 k"sv,     3, COLFLAGS_FLOATSIZE },
		{ 1023,           L"…3"sv,       L"…k"sv,     2, COLFLAGS_FLOATSIZE },

		{ 1000,       L"  1000"sv,   L"1.00 k"sv,     6, COLFLAGS_FLOATSIZE },
		{ 1000,        L" 1000"sv,    L"1.0 k"sv,     5, COLFLAGS_FLOATSIZE },
		{ 1000,         L"1000"sv,     L" 1 k"sv,     4, COLFLAGS_FLOATSIZE },
		{ 1000,          L"…00"sv,      L"1 k"sv,     3, COLFLAGS_FLOATSIZE },
		{ 1000,           L"…0"sv,       L"…k"sv,     2, COLFLAGS_FLOATSIZE },

		{ 999,        L"   999"sv,   L"   999"sv,     6, COLFLAGS_FLOATSIZE },
		{ 999,         L"  999"sv,    L"  999"sv,     5, COLFLAGS_FLOATSIZE },
		{ 999,          L" 999"sv,     L" 999"sv,     4, COLFLAGS_FLOATSIZE },
		{ 999,           L"999"sv,      L"999"sv,     3, COLFLAGS_FLOATSIZE },
		{ 999,            L"…9"sv,       L"…9"sv,     2, COLFLAGS_FLOATSIZE },

		{ max,  L"18446744073709551615"sv,  L"18446744073709551615"sv,     0, 0 },
		{ max,  L"18446744073709551615"sv,  L"18446744073709551615"sv,    20, 0 },
		{ max,   L"18014398509481984 K"sv,   L"18446744073709552 k"sv,    19, 0 },
		{ max,    L"  17592186044416 M"sv,    L"  18446744073710 m"sv,    18, 0 },
		{ max,     L" 17592186044416 M"sv,     L" 18446744073710 m"sv,    17, 0 },
		{ max,      L"17592186044416 M"sv,      L"18446744073710 m"sv,    16, 0 },
		{ max,       L"  17179869184 G"sv,       L"  18446744074 g"sv,    15, 0 },
		{ max,        L" 17179869184 G"sv,        L" 18446744074 g"sv,    14, 0 },
		{ max,         L"17179869184 G"sv,         L"18446744074 g"sv,    13, 0 },
		{ max,          L"  16777216 T"sv,          L"  18446744 t"sv,    12, 0 },
		{ max,           L" 16777216 T"sv,           L" 18446744 t"sv,    11, 0 },
		{ max,            L"16777216 T"sv,            L"18446744 t"sv,    10, 0 },
		{ max,             L"  16384 P"sv,             L"  18447 p"sv,     9, 0 },
		{ max,              L" 16384 P"sv,              L" 18447 p"sv,     8, 0 },
		{ max,               L"16384 P"sv,               L"18447 p"sv,     7, 0 },
		{ max,                L"  16 E"sv,                L"  18 e"sv,     6, 0 },
		{ max,                 L" 16 E"sv,                 L" 18 e"sv,     5, 0 },
		{ max,                  L"16 E"sv,                  L"18 e"sv,     4, 0 },
		{ max,                   L"… E"sv,                   L"… e"sv,     3, 0 },
		{ max,                    L"…E"sv,                    L"…e"sv,     2, 0 },
		{ max,                     L"…"sv,                     L"…"sv,     1, 0 },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(i.ResultBinary == FileSizeToStrInvariant(i.Size, i.Width, i.Flags));
		REQUIRE(i.ResultDecimal == FileSizeToStrInvariant(i.Size, i.Width, i.Flags | COLFLAGS_THOUSAND));
	}
}

TEST_CASE("ReplaceStrings")
{
	static const struct
	{
		string_view Src, Find, Replace, Result;
	}
	Tests[]
	{
		{ L"lorem ipsum dolor"sv,    L"loREm"sv,                {},               L" ipsum dolor"sv,      },
		{ L"lorem ipsum dolor"sv,    L"lorem"sv,                L"alpha"sv,       L"alpha ipsum dolor"sv, },
		{ L"lorem ipsum dolor"sv,    L"m"sv,                    L"q"sv,           L"loreq ipsuq dolor"sv, },
		{ L"lorem ipsum dolor"sv,    {},                        L"alpha"sv,       L"lorem ipsum dolor"sv, },
		{ L"lorem ipsum dolor"sv,    {},                        {},               L"lorem ipsum dolor"sv, },
		{ L"lorem ipsum dolor"sv,    L"lorem ipsum dolor"sv,    {},               {},                     },
		{ L"lorem ipsum dolor"sv,    L"lorem ipsum dolor"sv,    L"bravo"sv,       L"bravo"sv,             },
		{ L"lorem"sv,                L"lorem ipsum"sv,          L"charlie"sv,     L"lorem"sv,             },
	};

	string Src;
	for (const auto& i: Tests)
	{
		Src = i.Src;
		ReplaceStrings(Src, i.Find, i.Replace, true);
		REQUIRE(i.Result == Src);
	}
}

TEST_CASE("ReplaceStrings.within")
{
	{
		auto Str = L"99 little bugs in the code. 99 little bugs in the code"s;
		const auto Find = string_view(Str).substr(0, 2);
		const auto Replace = string_view(Str).substr(3, 6);
		ReplaceStrings(Str, Find, Replace);
		REQUIRE(Str == L"little little bugs in the code. little little bugs in the code"sv);
	}

	{
		auto Str = L"banana banana banana banana"s;
		const auto Find = string_view(Str).substr(21, 6);
		const auto Replace = string_view(Str).substr(2, 2);
		ReplaceStrings(Str, Find, Replace);
		REQUIRE(Str == L"na na na na"sv);
	}

	{
		auto Str = L"Alegría Macarena"s;
		const auto Find = string_view(Str).substr(0, 7);
		const auto Replace = string_view(Str).substr(8, 8);
		// A single replace should pick the fast path
		ReplaceStrings(Str, Find, Replace, false, 1);
		REQUIRE(Str == L"Macarena Macarena"sv);
	}
}

TEST_CASE("remove_duplicates")
{
	static const struct
	{
		wchar_t Char;
		bool IgnoreCase;
		string_view Src, Result;
	}
	Tests[]
	{
		{ L'1', false, {},               {},          },
		{ L'2', false, L"1"sv,           L"1"sv,      },
		{ L'1', false, L"12"sv,          L"12"sv,     },
		{ L'2', false, L"122"sv,         L"12"sv,     },
		{ L'1', false, L"122"sv,         L"122"sv,    },
		{ L'1', false, L"111"sv,         L"1"sv,      },
		{ L'1', false, L"1122"sv,        L"122"sv,    },
		{ L'2', false, L"1122"sv,        L"112"sv,    },
		{ L'a', false, L"qaaaz"sv,       L"qaz"sv,    },
		{ L'b', false, L"qaaaz"sv,       L"qaaaz"sv,  },
		{ L'a', false, L"qAaAz"sv,       L"qAaAz"sv,  },
		{ L'a', true,  L"qqAaAzz"sv,     L"qqAzz"sv,  },
		{ L'a', true,  L"qqaAazz"sv,     L"qqazz"sv,  },
	};

	string Src;
	for (const auto& i: Tests)
	{
		Src = i.Src;
		remove_duplicates(Src, i.Char, i.IgnoreCase);
		REQUIRE(Src == i.Result);
	}
}

TEST_CASE("wrapped_text")
{
	static const struct tests
	{
		string_view Src;
		size_t Width;
		std::initializer_list<const string_view> Result;
	}
	Tests[]
	{
		{ {}, 1, {
			}
		},
		{ L"AB\nCD"sv, 0, {
			L"AB"sv,
			L"CD"sv,
		}},
		{ L"12345"sv, 1, {
			L"1"sv,
			L"2"sv,
			L"3"sv,
			L"4"sv,
			L"5"sv,
		}},
		{ L"12345-67890,ABCDE"sv, 10, {
			L"12345-"sv,
			L"67890,"sv,
			L"ABCDE"sv,
		}},
		{ L"Supercalifragilisticexpialidocious"sv, 5, {
			L"Super"sv,
			L"calif"sv,
			L"ragil"sv,
			L"istic"sv,
			L"expia"sv,
			L"lidoc"sv,
			L"ious"sv,
		}},
		{ L"Dale a tu cuerpo alegría Macarena\nQue tu cuerpo es pa' darle alegría why cosa buena\nDale a tu cuerpo alegría, Macarena\nHey Macarena"sv, 35, {
			L"Dale a tu cuerpo alegría Macarena"sv,
			L"Que tu cuerpo es pa' darle alegría"sv,
			L"why cosa buena"sv,
			L"Dale a tu cuerpo alegría, Macarena"sv,
			L"Hey Macarena"sv,
		}},
		{ L"I used to wonder what friendship could be\nUntil you all shared its magic with me"sv, 2000, {
			L"I used to wonder what friendship could be"sv,
			L"Until you all shared its magic with me"sv,
		}},
		{ L"Rah, rah, ah, ah, ah, roma, roma, ma. Gaga, ooh, la, la"sv, 10, {
			L"Rah, rah,"sv,
			L"ah, ah,"sv,
			L"ah, roma,"sv,
			L"roma, ma."sv,
			L"Gaga, ooh,"sv,
			L"la, la"sv,
		}},
		{ L"Ma-i-a hi\nMa-i-a hu\nMa-i-a ho\nMa-i-a ha-ha"sv, 3, {
			L"Ma-"sv,
			L"i-a"sv,
			L"hi"sv,
			L"Ma-"sv,
			L"i-a"sv,
			L"hu"sv,
			L"Ma-"sv,
			L"i-a"sv,
			L"ho"sv,
			L"Ma-"sv,
			L"i-a"sv,
			L"ha-"sv,
			L"ha"sv,
		}},
	};

	for (const auto& Test: Tests)
	{
		auto Iterator = Test.Result.begin();
		for (const auto& i: wrapped_text(Test.Src, Test.Width))
		{
			REQUIRE(Iterator != Test.Result.end());

			if (Test.Width)
				REQUIRE(i.size() <= Test.Width);

			REQUIRE(i == *Iterator);
			++Iterator;
		}

		REQUIRE(Iterator == Test.Result.end());
	}
}

TEST_CASE("strmix.cut")
{
	static const struct
	{
		string_view Src;
		size_t Size;
		string_view ResultLeft, ResultRight;
	}
	Tests[]
	{
		{ {}, 0, {}, {}, },

		{ {}, 1, {}, {}, },

		{ L"1"sv, 0, {}, {}, },
		{ L"1"sv, 1, L"1"sv, L"1"sv, },
		{ L"1"sv, 2, L"1"sv, L"1"sv, },

		{ L"12345"sv, 0, {}, {}, },
		{ L"12345"sv, 1, L"5"sv, L"1"sv, },
		{ L"12345"sv, 3, L"345"sv, L"123"sv, },
		{ L"12345"sv, 6, L"12345"sv, L"12345"sv, },
	};

	for (const auto& i : Tests)
	{
		REQUIRE(cut_left(i.Src, i.Size) == i.ResultLeft);
		REQUIRE(cut_right(i.Src, i.Size) == i.ResultRight);
	}
}

TEST_CASE("strmix.pad")
{
	static const struct
	{
		string_view Src;
		size_t Size;
		string_view ResultLeft, ResultRight;
	}
	Tests[]
	{
		{ {},         0, {},         {},         },

		{ {},         1, {},         {},         },

		{ L"1"sv,     0, {},         {},         },
		{ L"1"sv,     1, L"1"sv,     L"1"sv,     },
		{ L"1"sv,     2, L"1"sv,     L"1"sv,     },

		{ L"12345"sv, 0, {},         {},         },
		{ L"12345"sv, 1, L"5"sv,     L"1"sv,     },
		{ L"12345"sv, 3, L"345"sv,   L"123"sv,   },
		{ L"12345"sv, 6, L"12345"sv, L"12345"sv, },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(cut_left(i.Src, i.Size) == i.ResultLeft);
		REQUIRE(cut_right(i.Src, i.Size) == i.ResultRight);
	}
}

TEST_CASE("strmix.fit")
{
	static const struct
	{
		string_view Src;
		size_t Size;
		string_view ResultLeft, ResultCenter, ResultRight;
	}
	Tests[]
	{
		{ {},          0,   {},             {},             {},           },
		{ {},          1,   L" "sv,         L" "sv,         L" "sv,       },
		{ {},          2,   L"  "sv,        L"  "sv,        L"  "sv,      },

		{ L"1"sv,      0,   {},             {},             {},           },
		{ L"1"sv,      1,   L"1"sv,         L"1"sv,         L"1"sv,       },
		{ L"1"sv,      2,   L"1 "sv,        L"1 "sv,        L" 1"sv,      },

		{ L"12345"sv,  0,   {},             {},             {},           },
		{ L"12345"sv,  1,   L"…"sv,         L"…"sv,         L"…"sv,       },
		{ L"12345"sv,  3,   L"12…"sv,       L"12…"sv,       L"12…"sv,     },
		{ L"12345"sv,  5,   L"12345"sv,     L"12345"sv,     L"12345"sv,   },
		{ L"12345"sv,  7,   L"12345  "sv,   L" 12345 "sv,   L"  12345"sv, },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(fit_to_left(string(i.Src), i.Size) == i.ResultLeft);
		REQUIRE(fit_to_center(string(i.Src), i.Size) == i.ResultCenter);
		REQUIRE(fit_to_right(string(i.Src), i.Size) == i.ResultRight);
	}
}

TEST_CASE("truncate")
{
	static const struct tests
	{
		string_view Src;
		struct size
		{
			size_t Size;
			string_view ResultLeft, ResultCenter, ResultRight, ResultPath;
		};
		std::initializer_list<size> Sizes;
	}
	Tests[]
	{
		{ {}, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  {},               {},               {},               {},              },
			{ 2,  {},               {},               {},               {},              },
			{ 3,  {},               {},               {},               {},              },
			{ 4,  {},               {},               {},               {},              },
		}},
		{ L"0"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"0"sv,           L"0"sv,           L"0"sv,           L"0"sv,          },
			{ 2,  L"0"sv,           L"0"sv,           L"0"sv,           L"0"sv,          },
		}},
		{ L"01"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"…"sv,           L"…"sv,           L"…"sv,           L"…"sv,          },
			{ 2,  L"01"sv,          L"01"sv,          L"01"sv,          L"01"sv,         },
			{ 3,  L"01"sv,          L"01"sv,          L"01"sv,          L"01"sv,         },
		}},
		{ L"012"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"…"sv,           L"…"sv,           L"…"sv,           L"…"sv,          },
			{ 2,  L"…2"sv,          L"…2"sv,          L"0…"sv,          L"…2"sv,         },
			{ 3,  L"012"sv,         L"012"sv,         L"012"sv,         L"012"sv,        },
			{ 4,  L"012"sv,         L"012"sv,         L"012"sv,         L"012"sv,        },
		}},

		{ L"0123"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"…"sv,           L"…"sv,           L"…"sv,           L"…"sv,          },
			{ 2,  L"…3"sv,          L"…3"sv,          L"0…"sv,          L"…3"sv,         },
			{ 3,  L"…23"sv,         L"0…3"sv,         L"01…"sv,         L"…23"sv,        },
			{ 4,  L"0123"sv,        L"0123"sv,        L"0123"sv,        L"0123"sv,       },
			{ 5,  L"0123"sv,        L"0123"sv,        L"0123"sv,        L"0123"sv,       },
		}},
		{ L"0123456789"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"…"sv,           L"…"sv,           L"…"sv,           L"…"sv,          },
			{ 2,  L"…9"sv,          L"…9"sv,          L"0…"sv,          L"…9"sv,         },
			{ 3,  L"…89"sv,         L"0…9"sv,         L"01…"sv,         L"…89"sv,        },
			{ 4,  L"…789"sv,        L"0…89"sv,        L"012…"sv,        L"…789"sv,       },
			{ 5,  L"…6789"sv,       L"01…89"sv,       L"0123…"sv,       L"…6789"sv,      },
			{ 6,  L"…56789"sv,      L"01…789"sv,      L"01234…"sv,      L"…56789"sv,     },
			{ 7,  L"…456789"sv,     L"012…789"sv,     L"012345…"sv,     L"…456789"sv,    },
			{ 8,  L"…3456789"sv,    L"012…6789"sv,    L"0123456…"sv,    L"…3456789"sv,   },
			{ 9,  L"…23456789"sv,   L"0123…6789"sv,   L"01234567…"sv,   L"…23456789"sv,  },
			{ 10, L"0123456789"sv,  L"0123456789"sv,  L"0123456789"sv,  L"0123456789"sv, },
			{ 20, L"0123456789"sv,  L"0123456789"sv,  L"0123456789"sv,  L"0123456789"sv, },
		}},

		{ L"c:/123/456"sv, {
			{ 0,  {},               {},               {},               {},              },
			{ 1,  L"…"sv,           L"…"sv,           L"…"sv,           L"…"sv,          },
			{ 2,  L"…6"sv,          L"…6"sv,          L"c…"sv,          L"c…"sv,         },
			{ 3,  L"…56"sv,         L"c…6"sv,         L"c:…"sv,         L"c:…"sv,        },
			{ 4,  L"…456"sv,        L"c…56"sv,        L"c:/…"sv,        L"c:/…"sv,       },
			{ 5,  L"…/456"sv,       L"c:…56"sv,       L"c:/1…"sv,       L"c:/…6"sv,      },
			{ 6,  L"…3/456"sv,      L"c:…456"sv,      L"c:/12…"sv,      L"c:/…56"sv,     },
			{ 7,  L"…23/456"sv,     L"c:/…456"sv,     L"c:/123…"sv,     L"c:/…456"sv,    },
			{ 8,  L"…123/456"sv,    L"c:/…/456"sv,    L"c:/123/…"sv,    L"c:/…/456"sv,   },
			{ 9,  L"…/123/456"sv,   L"c:/1…/456"sv,   L"c:/123/4…"sv,   L"c:/…3/456"sv,  },
			{ 10, L"c:/123/456"sv,  L"c:/123/456"sv,  L"c:/123/456"sv,  L"c:/123/456"sv, },
			{ 20, L"c:/123/456"sv,  L"c:/123/456"sv,  L"c:/123/456"sv,  L"c:/123/456"sv, },
		}},
	};

	static const struct
	{
		string(*Truncate)(string_view, size_t);
		wchar_t*(*TruncateLegacy)(wchar_t*, int);
		string_view tests::size::*StrAccessor;
	}
	Functions[]
	{
		{ truncate_left,   legacy::truncate_left,   &tests::size::ResultLeft   },
		{ truncate_center, {},                      &tests::size::ResultCenter },
		{ truncate_right,  {},                      &tests::size::ResultRight  },
		{ truncate_path,   legacy::truncate_path,   &tests::size::ResultPath   },
	};

	for (const auto& i: Tests)
	{
		for (const auto& Size: i.Sizes)
		{
			for (const auto& f: Functions)
			{
				const auto Baseline = std::invoke(f.StrAccessor, Size);

				REQUIRE(f.Truncate(string(i.Src), Size.Size) == Baseline);

				if (f.TruncateLegacy)
				{
					string Buffer(i.Src);
					REQUIRE(f.TruncateLegacy(Buffer.data(), static_cast<int>(Size.Size)) == Baseline);
				}
			}
		}
	}
}

TEST_CASE("IsCaseMixed")
{
	static const struct
	{
		string_view Src;
		bool Result;
	}
	Tests[]
	{
		{ {},             false },
		{ L"123"sv,       false },
		{ L"FUBAR"sv,     false },
		{ L"burrito"sv,   false },
		{ L"CamelCase"sv, true  },
		{ L"sPoNgEbOb"sv, true  },
		{ L"12345Nz67"sv, true  },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(i.Result == IsCaseMixed(i.Src));
	}
}

TEST_CASE("hex")
{
	static const struct
	{
		string_view Src, Numbers;
		bytes_view Bytes;
	}
	Tests[]
	{
		{ {},            {},          {},                },
		{ L" "sv,        {},          {},                },
		{ L"  "sv,       {},          {},                },
		{ L"12 "sv,      L"12"sv,     "\x12"_bv,         },
		{ L"12 3"sv,     L"1203"sv,   "\x12\x03"_bv,     },
		{ L"12 34"sv,    L"1234"sv,   "\x12\x34"_bv,     },
		{ L"12 34 56"sv, L"123456"sv, "\x12\x34\x56"_bv, },
	};

	for (const auto& i: Tests)
	{
		REQUIRE(ExtractHexString(i.Src) == i.Numbers);
		REQUIRE(HexStringToBlob(i.Numbers, 0) == i.Bytes);
		REQUIRE(BlobToHexString(i.Bytes, 0) == i.Numbers);
	}
}

TEST_CASE("hex.mask")
{
	REQUIRE(HexMask(1) == L"HH"sv);
	REQUIRE(HexMask(2) == L"HH HH"sv);
	REQUIRE(HexMask(3) == L"HH HH HH"sv);
}

TEST_CASE("xwcsncpy")
{
	static const struct
	{
		string_view Src;
	}
	Tests[]
	{
		{ L""sv,      },
		{ L"1"sv,     },
		{ L"12"sv,    },
		{ L"123"sv,   },
		{ L"1234"sv,  },
		{ L"12345"sv, },
	};

	const auto MaxBufferSize = std::ranges::fold_left(Tests, 0uz, [](size_t const Value, auto const& Item){ return std::max(Value, Item.Src.size()); }) + 1;

	for (const auto BufferSize: std::views::iota(1uz, MaxBufferSize + 1))
	{
		for (const auto& i: Tests)
		{
			wchar_t Buffer[10];
			assert(std::size(Buffer) >= BufferSize);
			xwcsncpy(Buffer, i.Src.data(), BufferSize);
			const auto ResultSize = BufferSize? std::min(i.Src.size(), BufferSize - 1) : 0;
			REQUIRE(std::equal(i.Src.cbegin(), i.Src.cbegin() + ResultSize, Buffer, Buffer + ResultSize));
			REQUIRE(Buffer[ResultSize] == L'\0');
		}
	}
}

TEST_CASE("SearchString.Regex")
{
	static const struct
	{
		string_view Haystack, Pattern;
		int StartPos;
		bool Reverse;
		bool Found;
		int ExpectedPos, ExpectedLength;
	}
	Tests[]
	{
		// Reverse search with cursor beyond EOL
		{ L"foo bar foo"sv, L"foo"sv, 100, true,  true,   8, 3 },
		{ L"foo bar foo"sv, L"foo"sv,  12, true,  true,   8, 3 },
		{ L"foo bar foo"sv, L"foo"sv,  11, true,  true,   8, 3 },
		{ L"foo bar foo"sv, L"foo"sv,   8, true,  true,   8, 3 },
		{ L"foo bar foo"sv, L"foo"sv,   7, true,  true,   0, 3 },
		{ L"foo bar foo"sv, L"foo"sv,  -1, true,  false,  0, 0 },
		{ L"foo bar foo"sv, L"baz"sv, 100, true,  false,  0, 0 },

		// Reverse zero-length / anchor matches beyond EOL
		{ L"abc"sv,         L"$"sv,    10, true,  true,   3, 0 },
		{ L""sv,            L"^$"sv,    5, true,  true,   0, 0 },

		// Forward search still rejects start positions beyond EOL
		{ L"foo bar foo"sv, L"foo"sv,   0, false, true,   0, 3 },
		{ L"foo bar foo"sv, L"foo"sv,  12, false, false,  0, 0 },
		{ L"foo bar foo"sv, L"foo"sv, 100, false, false,  0, 0 },
	};

	for (const auto& i: Tests)
	{
		RegExp re;
		re.Compile(i.Pattern, OP_OPTIMIZE);

		regex_match Match;
		exact_searcher const Searcher(i.Pattern);
		int CurPos = i.StartPos;
		int SearchLength = -1;

		const auto Found = SearchString(i.Haystack, i.Pattern, Searcher, re, Match, CurPos, { .Reverse = i.Reverse, .Regex = true }, SearchLength, L" "sv);

		REQUIRE(Found == i.Found);
		if (Found)
		{
			REQUIRE(CurPos == i.ExpectedPos);
			REQUIRE(SearchLength == i.ExpectedLength);
		}
	}
}
#endif
