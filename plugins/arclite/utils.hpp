#pragma once

enum TriState
{
	triTrue,
	triFalse,
	triUndef,
};

using ByteVector = std::vector<unsigned char>;

string word_wrap(string_view str, size_t wrap_bound);
string fit_str(string_view str, size_t size);
string center(string_view str, unsigned width);
std::string strip(std::string_view str);
string strip(string_view str);
int str_to_int(const std::string& str);
int str_to_int(const string& str);
string int_to_str(int val);
uint64_t str_to_uint(string_view str);
string uint_to_str(uint64_t val);
string widen(std::string_view str);
std::list<string> split_to_list(string_view str, string_view seps);
std::list<string> split_to_list(string_view str, wchar_t sep);
string combine(const std::list<string>& lst, wchar_t sep);
string format_data_size(uint64_t value, std::span<const string> suffixes);
bool is_slash(wchar_t c);
string remove_outer_quotes(string_view str);
string search_and_replace(string_view str, string_view search_str, string_view replace_str);
bool start_with_icase(string_view str, string_view prefix);
bool end_with_icase(string_view str, string_view suffix);
bool equal_icase(string_view str1, string_view str2);
bool less_icase(string_view str1, string_view str2);

string long_path(string_view path);
string long_path_norm(string_view path);

string add_trailing_slash(string_view path);
string del_trailing_slash(string_view path);

string extract_path_root(string_view path);
string extract_file_name(string_view path);
string extract_file_path(string_view path);
string extract_file_ext(string_view path);
bool is_root_path(string_view path);
bool is_unc_path(string_view path);
bool is_absolute_path(string_view path);
string remove_path_root(string_view path);
string correct_filename(string_view orig_name, int mode, bool alt_stream);

void copy_to_fixed_null_terminated_buffer(string_view str, std::span<wchar_t> buffer);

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
