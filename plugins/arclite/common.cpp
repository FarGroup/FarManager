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

UInt64 get_module_version(const std::wstring& file_path)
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

UInt64 parse_size_string(const std::wstring_view str)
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
		wchar_t mod_ch = str[i];
		UInt64 mod_mul;
		if (mod_ch == L'K' || mod_ch == L'k') mod_mul = 1024;
		else if (mod_ch == L'M' || mod_ch == L'm') mod_mul = 1024 * 1024;
		else if (mod_ch == L'G' || mod_ch == L'g') mod_mul = 1024 * 1024 * 1024;
		else mod_mul = 1;
		size *= mod_mul;
	}
	return size;
}

// expand macros enclosed in question marks
std::wstring expand_macros(const std::wstring_view text)
{
	std::wstring result;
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
		std::wstring mresult;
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

std::wstring load_file(const std::wstring_view file_path, unsigned* code_page)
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

std::wstring auto_rename(const std::wstring_view file_path)
{
	if (!File::exists(file_path))
		return std::wstring{ file_path };

	for (int n = 0; ; ++n)
	{
		const auto name = concat(file_path, L'.', int_to_str(n));
		if (!File::exists(name))
			return name;
	}
}
