#include "utils.hpp"

#include <string_utils.hpp>

std::wstring long_path(const std::wstring_view path)
{
	if (path.starts_with(L"\\\\"sv))
	{
		if (path.substr(2).starts_with(L"?\\"sv) || path.substr(2).starts_with(L".\\"sv))
			return std::wstring(path);

		return L"\\\\?\\UNC"sv + path.substr(1);
	}

	return L"\\\\?\\"sv + path;
}

std::wstring long_path_norm(const std::wstring_view path)
{
	auto nt_path = long_path(path);
	auto p = nt_path.find(L'/');
	while (p != nt_path.npos)
	{
		nt_path[p] = L'\\';
		p = nt_path.find(L'/', p + 1);
	}
	return nt_path;
}

std::wstring add_trailing_slash(const std::wstring_view path)
{
	if (path.empty() || path[path.size() - 1] == L'\\')
		return std::wstring(path);

	return path + L'\\';
}

std::wstring del_trailing_slash(const std::wstring_view path)
{
	if (path.size() < 2 || path[path.size() - 1] != L'\\')
		return std::wstring(path);

	return std::wstring(path.substr(0, path.size() - 1));
}

static void locate_path_root(const std::wstring_view path, size_t& path_root_len, bool& is_unc_path)
{
	unsigned prefix_len = 0;
	is_unc_path = false;
	if (path.starts_with(L"\\\\"sv))
	{
		if (path.substr(2).starts_with(L"?\\UNC\\"sv))
		{
			prefix_len = 8;
			is_unc_path = true;
		}
		else if (path.substr(2).starts_with(L"?\\"sv) || path.substr(2).starts_with(L".\\"sv))
		{
			prefix_len = 4;
		}
		else
		{
			prefix_len = 2;
			is_unc_path = true;
		}
	}
	if (!prefix_len && (path.empty() || !path.substr(1).starts_with(L":\\"sv)))
	{
		path_root_len = 0;
	}
	else
	{
		auto p = path.find(L'\\', prefix_len);
		if (p == path.npos)
		{
			p = path.size();
		}
		if (is_unc_path)
		{
			p = path.find(L'\\', p + 1);
			if (p == path.npos)
			{
				p = path.size();
			}
		}
		path_root_len = p;
	}
}

std::wstring extract_path_root(const std::wstring_view path)
{
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len)
		return path.substr(0, path_root_len) + L'\\';

	return {};
}

std::wstring extract_file_name(const std::wstring_view path)
{
	const auto pos = path.rfind(L'\\') + 1;
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len && pos <= path_root_len)
		return {};

	return std::wstring{ path.substr(pos) };
}

std::wstring extract_file_path(const std::wstring_view path)
{
	auto pos = path.rfind(L'\\');
	if (pos == path.npos)
		pos = 0;
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len && pos <= path_root_len)
		return path.substr(0, path_root_len) + L'\\';

	return std::wstring{ path.substr(0, pos) };
}

std::wstring extract_file_ext(const std::wstring_view path)
{
	const auto ext_pos = path.rfind(L'.');
	if (ext_pos == path.npos)
		return {};

	const auto name_pos = path.rfind(L'\\') + 1;
	if (ext_pos <= name_pos)
		return {};

	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len && ext_pos <= path_root_len)
		return {};

	return std::wstring{ path.substr(ext_pos) };
}

bool is_root_path(const std::wstring_view path)
{
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	return (path.size() == path_root_len) || ((path.size() == path_root_len + 1) && (path[path.size() - 1] == L'\\'));
}

bool is_unc_path(const std::wstring_view path)
{
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	return is_unc_path;
}

bool is_absolute_path(const std::wstring_view path)
{
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len == 0)
		return false;
	auto p1 = path_root_len;
	while (p1 != path.size())
	{
		p1 += 1;
		auto p2 = path.find(L'\\', p1);
		if (p2 == path.npos)
			p2 = path.size();
		auto sz = p2 - p1;
		if (sz == 1 && path[p1] == L'.')
			return false;
		if (sz == 2 && path[p1] == L'.' && path[p1 + 1] == L'.')
			return false;
		p1 = p2;
	}
	return true;
}

std::wstring remove_path_root(const std::wstring_view path)
{
	size_t path_root_len;
	bool is_unc_path;
	locate_path_root(path, path_root_len, is_unc_path);
	if (path_root_len < path.size() && path[path_root_len] == L'\\')
		++path_root_len;
	return std::wstring{ path.substr(path_root_len) };
}

//-----------------------------------------------------------------------------

static const wchar_t simple_replace_char = L'_';
static const std::wstring_view simple_replace_str = L"_"sv;

// '<'
static const wchar_t LeftPointing_Double_Angle_Quotation_Mark = L'«';
//static const wchar_t Single_LeftPointing_Angle_Quotation_Mark  = L'‹';

// '>'
static const wchar_t RightPointing_Double_Angle_Quotation_Mark = L'»';
//static const wchar_t Single_RightPointing_Angle_Quotation_Mark = L'›';

static wchar_t quotes2[2] = { LeftPointing_Double_Angle_Quotation_Mark, RightPointing_Double_Angle_Quotation_Mark };
//static wchar_t quotes1[2] = { Single_LeftPointing_Angle_Quotation_Mark, Single_RightPointing_Angle_Quotation_Mark };

// ':'
//static const wchar_t Division_Sign = L'÷';
//static const wchar_t Identical_To = L'≡';
static const wchar_t Horizontal_Ellipsis = L'…';
static const wchar_t Armenian_Full_Stop = L'։'; // --missed in Lucida Console font
//static const wchar_t Raised Colon = L'˸'; // --missed in Lucida Console font
static wchar_t colons[2] = { Horizontal_Ellipsis, Armenian_Full_Stop };

// '*'
static const wchar_t Currency_Sign = L'¤';
static const wchar_t Six_Pointed_Black_Star = L'✶'; // --missed in Lucida Console font
static wchar_t asterisks[2] = { Currency_Sign, Six_Pointed_Black_Star };

// '?'
static const wchar_t Inverted_Question_Mark = L'¿';
//static const wchar_t Interrobang = L'‽'; // --missed in Lucida Console font

// '|'
static const wchar_t Broken_Bar = L'¦';
//static const wchar_t Dental_Click = L'ǀ'; // --missed in Lucida Console font

// '"'
static const wchar_t Left_Double_Quotation_Mark = L'“';
static const wchar_t Right_Double_Quotation_Mark = L'”';
static wchar_t quotes3[2] = { Left_Double_Quotation_Mark, Right_Double_Quotation_Mark };

// '/'
static const wchar_t Fraction_Slash = L'⁄';

// '\'
static const wchar_t Not_Sign = L'¬';

//static const wchar_t Middle_Dot = L'·';

static const wchar_t control_chars[]
{
	L'☺', // \x01 (White Smiling Face)
	L'☻', // \x02 (Black Smiling Face)
	L'♥', // \x03 (Black Heart Suit)
	L'♦', // \x04 (Black Diamond Suit)
	L'♣', // \x05 (Black Club Suit)
	L'♠', // \x06 (Black Spade Suit)
	L'•', // \x07 (Bullet)
	L'◘', // \x08 (Inverse Bullet)
	L'○', // \x09 (White Circle)
	L'◙', // \x0A (Inverse White Circle)
	L'♂', // \x0B (Male Sign)
	L'♀', // \x0C (Female Sign)
	L'♪', // \x0D (Eight Note)
	L'♫', // \x0E (Beamed Eight Note)
	L'☼', // \x0F (White Sun With Rays)
	L'►', // \x10 (Black Right-Pointing Pointer)
	L'◄', // \x11 (Black Left-Pointing Pointer)
	L'↕', // \x12 (Up Down Arrow)
	L'‼', // \x13 (Double Exclamation Mark)
	L'¶', // \x14 (Pilcrow Sign)
	L'§', // \x15 (Section Sign)
	L'▬', // \x16 (Black Rectangle)
	L'↨', // \x17 (Up Down Arrow With Base)
	L'↑', // \x18 (Upwards Arrow)
	L'↓', // \x19 (Downwards Arrow)
	L'→', // \x1A (Rightwards Arrow)
	L'←', // \x1B (Leftwards Arrow)
	L'∟', // \x1C (Right Angle)
	L'↔', // \x1D (Left Right Arrow)
	L'▲', // \x1E (Black Up-Pointing Triangle)
	L'▼', // \x1F (Black Down-Pointing Triangle)
};

//-----------------------------------------------------------------------------

static const std::wstring_view reserved_names[]
{
	L"CON"sv,
	L"PRN"sv,
	L"AUX"sv,
	L"NUL"sv,
	L"COM9"sv,
	L"LPT9"sv,
};

static bool is_matched(const std::wstring_view name, const std::wstring_view res)
{
	size_t i = 0, len = name.size();
	while (i < len && i < res.size())
	{
		auto c1 = res[i];
		auto c2 = name[i];
		if (c1 == L'9')
		{
			if (c2 < '0' || c2 > L'9')
				return false;
		}
		else
		{
			if (c1 != static_cast<wchar_t>(reinterpret_cast<size_t>(CharUpper(reinterpret_cast<LPWSTR>(static_cast<size_t>(c2))))))
				return false;
		}
		++i;
	}
	if (i != res.size())
		return false;

	while (i < len)
	{
		if (name[i] == L'.')
			return true;
		else if (name[i] != L' ')
			return false;
		++i;
	}
	return true;
}

static bool is_reserved_name(const std::wstring_view name)
{
	for (const auto& res: reserved_names)
	{
		if (is_matched(name, res))
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------

std::wstring correct_filename(const std::wstring_view orig_name, int mode, bool alt_stream)
{
	bool correct_empty = (mode & 0x10) != 0;
	bool remove_final_dotsp = (mode & 0x20) != 0;
	bool correct_reserved = (mode & 0x40) != 0;
	int m = std::min(mode & 0x0f, 3);

	std::wstring name{ orig_name };
	if (m > 0)
	{
		int i = 0, q = 0;
		for (const auto c: name)
		{
			switch (c)
			{
			case L'<':
				name[i] = m > 1? quotes2[0] : simple_replace_char;
				break;
			case L'>':
				name[i] = m > 1? quotes2[1] : simple_replace_char;
				break;
			case L':':
				name[i] = alt_stream? c : (m > 1? colons[m - 2] : simple_replace_char);
				break;
			case L'*':
				name[i] = m > 1? asterisks[m - 2] : simple_replace_char;
				break;
			case L'?':
				name[i] = m > 1? Inverted_Question_Mark : simple_replace_char;
				break;
			case L'|':
				name[i] = m > 1? Broken_Bar : simple_replace_char;
				break;
			case L'"':
				name[i] = m > 1? quotes3[q] : simple_replace_char; q = 1 - q;
				break;
			case L'/':
				name[i] = m > 1? Fraction_Slash : simple_replace_char;
				break;
			case L'\\':
				name[i] = m > 1? Not_Sign : simple_replace_char;
				break;
			default:
				if (c < L' ' && c > L'\0') name[i] = m > 1? control_chars[c - L'\x01'] : simple_replace_char;
				break;
			}
			++i;
		}
	}

	if (correct_reserved)
	{
		if (is_reserved_name(name))
			name = simple_replace_str + name;
	}

	if (remove_final_dotsp)
	{
		while (!name.empty() && (name.back() == L'.' || name.back() == L' '))
			name.pop_back();
	}

	if (name.empty() && correct_empty)
	{
		name = simple_replace_str;
	}

	return name;
}
