#pragma once

enum TriState
{
	triTrue,
	triFalse,
	triUndef,
};

using ByteVector = std::vector<unsigned char>;

std::wstring word_wrap(std::wstring_view str, size_t wrap_bound);
std::wstring fit_str(std::wstring_view str, size_t size);
std::wstring center(std::wstring_view str, unsigned width);
std::string strip(std::string_view str);
std::wstring strip(std::wstring_view str);
int str_to_int(const std::string& str);
int str_to_int(const std::wstring& str);
std::wstring int_to_str(int val);
uint64_t str_to_uint(std::wstring_view str);
std::wstring uint_to_str(uint64_t val);
std::wstring widen(std::string_view str);
std::list<std::wstring> split_to_list(std::wstring_view str, std::wstring_view seps);
std::list<std::wstring> split_to_list(std::wstring_view str, wchar_t sep);
std::wstring combine(const std::list<std::wstring>& lst, wchar_t sep);
std::wstring format_data_size(uint64_t value, std::span<const std::wstring> suffixes);
bool is_slash(wchar_t c);
std::wstring remove_outer_quotes(std::wstring_view str);
std::wstring search_and_replace(std::wstring_view str, std::wstring_view search_str, std::wstring_view replace_str);
bool start_with_icase(std::wstring_view str, std::wstring_view prefix);
bool end_with_icase(std::wstring_view str, std::wstring_view suffix);
bool equal_icase(std::wstring_view str1, std::wstring_view str2);
bool less_icase(std::wstring_view str1, std::wstring_view str2);

std::wstring long_path(std::wstring_view path);
std::wstring long_path_norm(std::wstring_view path);

std::wstring add_trailing_slash(std::wstring_view path);
std::wstring del_trailing_slash(std::wstring_view path);

std::wstring extract_path_root(std::wstring_view path);
std::wstring extract_file_name(std::wstring_view path);
std::wstring extract_file_path(std::wstring_view path);
std::wstring extract_file_ext(std::wstring_view path);
bool is_root_path(std::wstring_view path);
bool is_unc_path(std::wstring_view path);
bool is_absolute_path(std::wstring_view path);
std::wstring remove_path_root(std::wstring_view path);
std::wstring correct_filename(std::wstring_view orig_name, int mode, bool alt_stream);

void copy_to_fixed_null_terminated_buffer(std::wstring_view str, std::span<wchar_t> buffer);

template<class T>
const T* null_to_empty(const T* Str) { static const T empty = T(); return Str? Str : &empty; }

int al_round(double d);

class NonCopyable
{
protected:
	NonCopyable() {}
	~NonCopyable() {}

private:
	NonCopyable(const NonCopyable&);
	NonCopyable& operator=(const NonCopyable&);
};

template<typename Type>
class Buffer
{
public:
	Buffer() = default;

	explicit Buffer(size_t size)
	{
		buffer = std::make_unique<Type[]>(size);
		buf_size = size;
	}

	void resize(size_t size)
	{
		buffer = {};
		buf_size = 0;

		buffer = std::make_unique<Type[]>(size);
		buf_size = size;
	}

	Type* data()
	{
		return buffer.get();
	}

	size_t size() const
	{
		return buf_size;
	}

	void clear() const
	{
		memset(buffer.get(), 0, buf_size * sizeof(Type));
	}

private:
	std::unique_ptr<Type[]> buffer;
	size_t buf_size{};
};
