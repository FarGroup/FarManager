#include "utils.hpp"
#include "comutils.hpp"
#include "sysutils.hpp"
#include "farutils.hpp"
#include "error.hpp"
#include "common.hpp"
#include "guids.hpp"

#include <string_utils.hpp>

Error g_com_error;

int al_round(double d)
{
	double a = fabs(d);
	auto res = static_cast<int>(a);
	double frac = a - res;
	if (frac >= 0.5)
		++res;
	if (d >= 0)
		return res;
	else
		return -res;
}

unsigned calc_percent(UInt64 completed, UInt64 total)
{
	unsigned percent;
	if (total == 0)
		percent = 0;
	else
		percent = al_round(static_cast<double>(completed) / static_cast<double>(total) * 100);
	if (percent > 100)
		percent = 100;
	return percent;
}

UInt64 get_module_version(const string& file_path)
{
	UInt64 version = 0;
	DWORD dw_handle;
	if (const auto ver_size = GetFileVersionInfoSize(file_path.c_str(), &dw_handle))
	{
		Buffer<unsigned char> ver_block(ver_size);
		if (GetFileVersionInfo(file_path.c_str(), dw_handle, ver_size, ver_block.data()))
		{
			VS_FIXEDFILEINFO* fixed_file_info;
			UINT len;
			if (VerQueryValue(ver_block.data(), L"\\", reinterpret_cast<LPVOID*>(&fixed_file_info), &len))
			{
				return (static_cast<UInt64>(fixed_file_info->dwFileVersionMS) << 32) + fixed_file_info->dwFileVersionLS;
			}
		}
	}
	return version;
}

UInt64 parse_size_string(const string_view str)
{
	UInt64 size = 0;
	size_t i = 0;
	while (i < str.size() && str[i] >= L'0' && str[i] <= L'9')
	{
		size = size * 10 + (str[i] - L'0');
		++i;
	}
	while (i < str.size() && str[i] == L' ') ++i;
	if (i < str.size())
	{
		enum mul: UInt64
		{
			K = 1024,
			M = 1024 * K,
			G = 1024 * M,
			T = 1024 * G,
			P = 1024 * T,
			E = 1024 * P
		};

		switch (str[i])
		{
		case L'K': case L'k': size *= mul::K; break;
		case L'M': case L'm': size *= mul::M; break;
		case L'G': case L'g': size *= mul::G; break;
		case L'T': case L't': size *= mul::T; break;
		case L'P': case L'p': size *= mul::P; break;
		case L'E': case L'e': size *= mul::E; break;
		default:
			break;
		}

	}
	return size;
}

// expand macros enclosed in question marks
string expand_macros(const string_view text)
{
	string result;
	size_t pos = 0;
	while (true)
	{
		const wchar_t c_macro_sep = L'?';
		const auto b_pos = text.find(c_macro_sep, pos);
		if (b_pos == text.npos)
			break;
		const auto e_pos = text.find(c_macro_sep, b_pos + 1);
		if (e_pos == text.npos)
			break;

		const auto macro = L"print("sv + text.substr(b_pos + 1, e_pos - b_pos - 1) + L") Keys('Enter')"sv;
		string mresult;
		if (Far::post_macro(macro))
			Far::input_dlg(c_generic_guid, {}, {}, mresult);
		else
			FAIL(E_ABORT);

		result.append(text.data() + pos, b_pos - pos);
		result.append(mresult);
		pos = e_pos + 1;
	}
	result.append(text.data() + pos, text.size() - pos);
	return result;
}

string load_file(const string_view file_path, unsigned* code_page)
{
	File file(file_path, FILE_READ_DATA, FILE_SHARE_READ, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
	Buffer<char> buffer(file.size());
	const auto size = static_cast<unsigned>(file.read(buffer.data(), buffer.size()));
	if (size >= 2 && buffer.data()[0] == '\xFF' && buffer.data()[1] == '\xFE')
	{
		if (code_page)
			*code_page = CP_UTF16LE;
		return { reinterpret_cast<wchar_t*>(buffer.data() + 2), (buffer.size() - 2) / 2 };
	}

	if (size >= 3 && buffer.data()[0] == '\xEF' && buffer.data()[1] == '\xBB' && buffer.data()[2] == '\xBF')
	{
		if (code_page)
			*code_page = CP_UTF8;
		return ansi_to_unicode({ buffer.data() + 3, size - 3 }, CP_UTF8);
	}

	if (code_page)
		*code_page = CP_ACP;
	return ansi_to_unicode({ buffer.data(), size }, CP_ACP);
}

string auto_rename(const string_view file_path)
{
	if (!File::exists(file_path))
		return string{ file_path };

	for (int n = 0; ; ++n)
	{
		const auto name = concat(file_path, L'.', int_to_str(n));
		if (!File::exists(name))
			return name;
	}
}
