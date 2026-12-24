#pragma once

#include "utils.hpp"

#ifdef DEBUG
#define DEBUG_OUTPUT(msg) OutputDebugString(((msg) + L'\n').c_str())
#else
#define DEBUG_OUTPUT(msg)
#endif

extern HINSTANCE g_h_instance;

std::wstring get_system_message(HRESULT hr, DWORD lang_id = 0);
std::wstring get_console_title();
bool wait_for_single_object(HANDLE handle, DWORD timeout);
std::wstring ansi_to_unicode(std::string_view str, unsigned code_page);
std::string unicode_to_ansi(std::wstring_view str, unsigned code_page);
std::wstring expand_env_vars(const std::wstring& str);
std::wstring get_full_path_name(const std::wstring& path);
std::wstring get_current_directory();

class CriticalSection: NonCopyable, CRITICAL_SECTION
{
public:
	CriticalSection()
	{
		InitializeCriticalSection(this);
	}

	virtual ~CriticalSection()
	{
		DeleteCriticalSection(this);
	}

	friend class CriticalSectionLock;
};

CriticalSection& GetSync();
CriticalSection& GetExportSync();

class CriticalSectionLock: NonCopyable
{
public:
	explicit CriticalSectionLock(CriticalSection& cs):
		m_cs(cs)
	{
		EnterCriticalSection(&m_cs);
	}

	~CriticalSectionLock()
	{
		LeaveCriticalSection(&m_cs);
	}

private:
	CriticalSection& m_cs;
};

struct FindData: WIN32_FIND_DATAW
{
	bool is_dir() const
	{
		return (dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	uint64_t size() const
	{
		return (static_cast<uint64_t>(nFileSizeHigh) << 32) | nFileSizeLow;
	}

	void set_size(uint64_t size)
	{
		nFileSizeLow = static_cast<DWORD>(size & 0xFFFFFFFF);
		nFileSizeHigh = static_cast<DWORD>(size >> 32);
	}

	FILETIME ftChangeTime;
};

class File: NonCopyable
{
public:
	File() noexcept;
	~File() noexcept;
	File(std::wstring_view file_path, DWORD desired_access, DWORD share_mode, DWORD creation_disposition, DWORD flags_and_attributes);
	void open(std::wstring_view file_path, DWORD desired_access, DWORD share_mode, DWORD creation_disposition, DWORD flags_and_attributes);
	bool open_nt(std::wstring_view file_path, DWORD desired_access, DWORD share_mode, DWORD creation_disposition, DWORD flags_and_attributes) noexcept;
	void close() noexcept;

	bool is_open() const noexcept
	{
		return h_file != INVALID_HANDLE_VALUE;
	}

	HANDLE handle() const noexcept
	{
		return h_file;
	}

	const std::wstring& path() const noexcept
	{
		return m_file_path;
	}

	uint64_t size() const;
	bool size_nt(uint64_t& file_size) const noexcept;
	size_t read(void* data, size_t size) const;
	bool read_nt(void* data, size_t size, size_t& size_read) const noexcept;
	size_t write(const void* data, size_t size) const;
	bool write_nt(const void* data, size_t size, size_t& size_written) const noexcept;
	void set_time(const FILETIME& ctime, const FILETIME& atime, const FILETIME& mtime, const FILETIME& chtime) const;
	bool set_time_nt(const FILETIME& ctime, const FILETIME& atime, const FILETIME& mtime, const FILETIME& chtime) const noexcept;
	bool copy_ctime_from(std::wstring_view source_file) const noexcept;
	uint64_t set_pos(int64_t offset, DWORD method = FILE_BEGIN) const;
	bool set_pos_nt(int64_t offset, DWORD method = FILE_BEGIN, uint64_t* new_pos = {}) const noexcept;
	void set_end() const;
	bool set_end_nt() const noexcept;
	bool get_info_nt(BY_HANDLE_FILE_INFORMATION& info) const noexcept;

	template<typename Type> bool io_control_out_nt(DWORD code, Type& data) noexcept
	{
		DWORD size_ret;
		return DeviceIoControl(h_file, code, {}, 0, &data, sizeof(Type), &size_ret, {}) != 0;
	}

	static DWORD attributes(std::wstring_view file_path) noexcept;
	static bool attributes_ex(std::wstring_view file_path, WIN32_FILE_ATTRIBUTE_DATA* ex_attrs) noexcept;
	static bool exists(std::wstring_view file_path) noexcept;
	static void set_attr(std::wstring_view file_path, DWORD attr);
	static bool set_attr_nt(std::wstring_view file_path, DWORD attr) noexcept;
	static void delete_file(std::wstring_view file_path);
	static bool delete_file_nt(std::wstring_view file_path) noexcept;
	static void create_dir(std::wstring_view dir_path);
	static bool create_dir_nt(std::wstring_view dir_path) noexcept;
	static void remove_dir(std::wstring_view dir_path);
	static bool remove_dir_nt(std::wstring_view dir_path) noexcept;
	static void move_file(std::wstring_view file_path, std::wstring_view new_path, DWORD flags);
	static bool move_file_nt(std::wstring_view file_path, std::wstring_view new_path, DWORD flags) noexcept;
	static FindData get_find_data(std::wstring_view file_path);
	static bool get_find_data_nt(std::wstring_view file_path, FindData& find_data) noexcept;

protected:
	HANDLE h_file;
	std::wstring m_file_path;
};

class Key: NonCopyable
{
public:
	Key() = default;
	~Key();
	Key(HKEY h_parent, LPCWSTR sub_key, REGSAM sam_desired, bool create);
	Key& open(HKEY h_parent, LPCWSTR sub_key, REGSAM sam_desired, bool create);
	bool open_nt(HKEY h_parent, LPCWSTR sub_key, REGSAM sam_desired, bool create) noexcept;
	void close() noexcept;
	bool query_bool(const wchar_t* name) const;
	bool query_bool_nt(bool& value, const wchar_t* name) const noexcept;
	unsigned query_int(const wchar_t* name) const;
	bool query_int_nt(unsigned& value, const wchar_t* name) const noexcept;
	std::wstring query_str(const wchar_t* name) const;
	bool query_str_nt(std::wstring& value, const wchar_t* name) const noexcept;
	ByteVector query_binary(const wchar_t* name) const;
	bool query_binary_nt(ByteVector& value, const wchar_t* name) const noexcept;
	void set_bool(const wchar_t* name, bool value) const;
	bool set_bool_nt(const wchar_t* name, bool value) const noexcept;
	void set_int(const wchar_t* name, unsigned value) const;
	bool set_int_nt(const wchar_t* name, unsigned value) const noexcept;
	void set_str(const wchar_t* name, const std::wstring& value) const;
	bool set_str_nt(const wchar_t* name, const std::wstring& value) const noexcept;
	void set_binary(const wchar_t* name, const unsigned char* value, unsigned size) const;
	bool set_binary_nt(const wchar_t* name, const unsigned char* value, unsigned size) const noexcept;
	void delete_value(const wchar_t* name) const;
	bool delete_value_nt(const wchar_t* name) const noexcept;
	std::vector<std::wstring> enum_sub_keys() const;
	bool enum_sub_keys_nt(std::vector<std::wstring>& names) const noexcept;
	void delete_sub_key(const wchar_t* name) const;
	bool delete_sub_key_nt(const wchar_t* name) const noexcept;

protected:
	HKEY h_key{};
};

class FileEnum: NonCopyable
{
public:
	explicit FileEnum(std::wstring_view file_mask) noexcept;
	~FileEnum();

	bool next();
	bool next_nt(bool& more) noexcept;

	const FindData& data() const noexcept
	{
		return find_data;
	}

	int far_enum_cb(const PluginPanelItem& item);

protected:
	std::wstring file_mask;
	HANDLE h_find{ INVALID_HANDLE_VALUE };
	FindData find_data{};
	int n_far_items{-1};
	std::list<FindData> far_items;
};

class DirList: public FileEnum
{
public:
	explicit DirList(std::wstring_view dir_path) noexcept;
};

std::wstring get_temp_path();

class TempFile: NonCopyable
{
public:
	TempFile();
	~TempFile();

	std::wstring get_path() const
	{
		return path;
	}

private:
	std::wstring path;
};

std::wstring format_file_time(const FILETIME& file_time);
std::wstring upcase(std::wstring_view str);
std::wstring create_guid();
void enable_lfh();
std::wstring search_path(const std::wstring& file_name);

class DisableSleepMode
{
public:
	DisableSleepMode()
	{
		saved_state = SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
	}

	~DisableSleepMode()
	{
		if (saved_state)
		{
			SetThreadExecutionState(saved_state);
		}
	}

private:
	EXECUTION_STATE saved_state;
};

class Patch7zCP
{
public:
	static void SetCP(UINT oemCP, UINT ansiCP);
};

std::pair<DWORD, DWORD> get_posix_and_nt_attributes(DWORD RawAttributes);
