#include "utils.hpp"

std::wstring word_wrap(const std::wstring_view str, size_t wrap_bound)
{
	std::wstring result;
	size_t begin_pos = 0;
	while (begin_pos < str.size())
	{
		auto end_pos = begin_pos + wrap_bound;
		if (end_pos < str.size())
		{
			for (auto i = end_pos; i > begin_pos; i--)
			{
				if (str[i - 1] == L' ')
				{
					end_pos = i;
					break;
				}
			}
		}
		else
		{
			end_pos = str.size();
		}
		auto trim_pos = end_pos;
		while (trim_pos > begin_pos && str[trim_pos - 1] == L' ') --trim_pos;
		if (trim_pos > begin_pos)
		{
			if (!result.empty())
				result.append(1, L'\n');
			result.append(str.data() + begin_pos, trim_pos - begin_pos);
		}
		begin_pos = end_pos;
	}
	return result;
}

std::wstring fit_str(const std::wstring_view str, size_t size)
{
	if (str.size() <= size)
		return std::wstring{ str };
	if (size <= 3)
		return std::wstring{ str.substr(0, size) };
	size -= 3; // place for ...
	return std::wstring(str).replace(size / 2, str.size() - size, L"..."sv);
}

std::wstring center(const std::wstring_view str, unsigned width)
{
	if (str.size() >= width)
		return std::wstring{ str };
	size_t lpad = (width - str.size()) / 2;
	size_t rpad = width - str.size() - lpad;
	std::wstring result(lpad, L' ');
	result.append(str);
	result.append(rpad, L' ');
	return result;
}

template<class CharType> std::basic_string<CharType> strip(const std::basic_string_view<CharType>& str)
{
	size_t hp = 0;
	size_t tp = str.size();
	while (hp < str.size() && (static_cast<unsigned>(str[hp]) <= 0x20 || str[hp] == 0x7F))
		++hp;
	if (hp < str.size())
		while (static_cast<unsigned>(str[tp - 1]) <= 0x20 || str[tp - 1] == 0x7F)
			--tp;
	return std::basic_string<CharType>{ str.substr(hp, tp - hp) };
}

std::string strip(const std::string_view str)
{
	return strip<std::string_view::value_type>(str);
}

std::wstring strip(const std::wstring_view str)
{
	return strip<std::wstring_view::value_type>(str);
}

int str_to_int(const std::string& str)
{
	return atoi(str.c_str());
}

int str_to_int(const std::wstring& str)
{
	return _wtoi(str.c_str());
}

std::wstring int_to_str(int val)
{
	wchar_t str[64];
	return _itow(val, str, 10);
}

uint64_t str_to_uint(const std::wstring_view str)
{
	uint64_t val = 0;
	for (const auto& i: str)
	{
		if (i < L'0' || i > L'9')
			break;

		val = val * 10 + (i - L'0');
	}
	return val;
}

std::wstring uint_to_str(uint64_t val)
{
	if (val == 0)
		return L"0"s;

	wchar_t str[32];
	auto pos = std::size(str);
	while (val)
	{
		--pos;
		str[pos] = val % 10 + L'0';
		val /= 10;
	}
	return std::wstring(str + pos, std::size(str) - pos);
}

std::wstring widen(const std::string_view str)
{
	return std::wstring(str.begin(), str.end());
}

std::list<std::wstring> split_to_list(const std::wstring_view str, const std::wstring_view seps)
{
	std::list<std::wstring> result;
	size_t begin = 0;
	while (begin < str.size())
	{
		auto end = str.find_first_of(seps, begin);
		if (end == str.npos)
			end = str.size();
		const auto sub_str = str.substr(begin, end - begin);
		result.emplace_back(sub_str);
		begin = end + 1;
	}
	return result;
}

std::list<std::wstring> split_to_list(const std::wstring_view str, wchar_t sep)
{
	return split_to_list(str, { &sep, 1 });
}

std::wstring combine(const std::list<std::wstring>& lst, wchar_t sep)
{
	size_t size = 0;
	for (const auto& str: lst)
	{
		if (size)
			++size;
		size += str.size();
	}
	std::wstring result;
	result.reserve(size);
	for (const auto& str: lst)
	{
		if (!result.empty())
			result.append(1, sep);
		result.append(str);
	}
	return result;
}

std::wstring format_data_size(uint64_t value, std::span<const std::wstring> suffixes)
{
	unsigned f = 0;
	uint64_t div = 1;
	while ((value / div >= 1000) && (f < 4))
	{
		++f;
		div *= 1024;
	}
	uint64_t v1 = value / div;

	uint64_t mul;
	if (v1 < 10) mul = 100;
	else if (v1 < 100) mul = 10;
	else mul = 1;

	uint64_t v2 = value % div;
	uint64_t d = v2 * mul * 10 / div % 10;
	v2 = v2 * mul / div;
	if (d >= 5)
	{
		if (v2 + 1 == mul)
		{
			v2 = 0;
			if ((v1 == 999) && (f < 4))
			{
				v1 = 0;
				v2 = 98;
				f += 1;
			}
			else v1 += 1;
		}
		else v2 += 1;
	}

	std::wstring result;
	wchar_t buf[65];
	_ui64tow(v1, buf, 10);
	result += buf;
	if (v2 != 0)
	{
		result += L'.';
		if ((v1 < 10) && (v2 < 10)) result += L'0';
		_ui64tow(v2, buf, 10);
		result += buf;
	}
	if (!suffixes[f].empty())
	{
		result += L' ';
		result += suffixes[f];
	}
	return result;
}

bool is_slash(wchar_t c)
{
	return c == L'\\' || c == L'/';
}

std::wstring remove_outer_quotes(std::wstring_view str)
{
	if (str.size() >= 2 && str.front() == L'"' && str.back() == L'"')
	{
		str.remove_prefix(1);
		str.remove_suffix(1);
	}

	return std::wstring{ str };
}

std::wstring search_and_replace(const std::wstring_view str, const std::wstring_view search_str, const std::wstring_view replace_str)
{
	assert(!search_str.empty());
	if (search_str.empty())
		return std::wstring{ str };
	std::wstring result;
	result.reserve(str.size());
	size_t pos1 = 0;
	while (true)
	{
		auto pos2 = str.find(search_str, pos1);
		if (pos2 != str.npos)
		{
			result.append(str, pos1, pos2 - pos1);
			result.append(replace_str);
			pos1 = pos2 + search_str.size();
		}
		else
		{
			result.append(str, pos1, str.size() - pos1);
			break;
		}
	}
	result.shrink_to_fit();
	return result;
}

bool start_with_icase(const std::wstring_view str, const std::wstring_view prefix)
{
	return str.size() >= prefix.size() && equal_icase(str.substr(0, prefix.size()), prefix);
}

bool end_with_icase(const std::wstring_view str, const std::wstring_view suffix)
{
	return str.size() >= suffix.size() && equal_icase(str.substr(str.size() - suffix.size()), suffix);
}

static auto three_way_compare(wchar_t const char1, wchar_t const char2)
{
	if (char1 == char2)
		return std::strong_ordering::equal;

	wchar_t buffer[]{ char1, char2 };
	CharUpperBuff(buffer, std::size(buffer));

	return buffer[0] <=> buffer[1];
}

bool equal_icase(const std::wstring_view str1, const std::wstring_view str2)
{
	if (str1 == str2)
		return true;

	return std::ranges::equal(str1, str2, [](const wchar_t char1, const wchar_t char2)
	{
		return three_way_compare(char1, char2) == 0;
	});
}

bool less_icase(const std::wstring_view str1, const std::wstring_view str2)
{
	if (str1 == str2)
		return false;

	return std::ranges::lexicographical_compare(str1, str2, [](const wchar_t char1, const wchar_t char2)
	{
		return three_way_compare(char1, char2) < 0;
	});
}

void copy_to_fixed_null_terminated_buffer(std::wstring_view str, std::span<wchar_t> buffer)
{
	*std::ranges::copy(str.substr(0, std::min(str.size(), buffer.size() - 1)), buffer.data()).out = {};
}
