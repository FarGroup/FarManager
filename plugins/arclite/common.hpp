#pragma once

#include "error.hpp"
#include "farutils.hpp"

using ArcType = ByteVector;
using ArcTypes = std::list<ArcType>;

using ErrorLog = std::list<Error>;

#define RETRY_OR_IGNORE_BEGIN \
	bool error_ignored = false; \
	while (true) \
	{ \
		try \
		{ \

#define RETRY_OR_IGNORE_END(ignore_errors, error_log, progress) \
			break; \
		} \
		catch (const Error& error) \
		{ \
			retry_or_ignore_error(error, error_ignored, ignore_errors, error_log, progress, true, true); \
			if (error_ignored) \
				break; \
		} \
	}

#define RETRY_END(progress) \
			break; \
		} \
		catch (const Error& error) \
		{ \
			bool ignore_errors = false; \
			ErrorLog error_log; \
			retry_or_ignore_error(error, error_ignored, ignore_errors, error_log, progress, true, false); \
		} \
	}

#define IGNORE_END(ignore_errors, error_log, progress) \
			break; \
		} \
		catch (const Error& error) \
		{ \
			retry_or_ignore_error(error, error_ignored, ignore_errors, error_log, progress, false, true); \
			if (error_ignored) break; \
		} \
	}

class ProgressMonitor: NonCopyable
{
public:
	friend class ProgressSuspend;
	explicit ProgressMonitor(std::wstring_view progress_title, bool progress_known = true, bool lazy = true);
	virtual ~ProgressMonitor();
	void update_ui(bool force = false);
	void clean();
	std::chrono::steady_clock::duration time_elapsed();

protected:
	virtual void do_update_ui() = 0;
	bool is_single_key(const KEY_EVENT_RECORD& key_event);
	void handle_esc();

	std::wstring progress_title;
	std::wstring progress_text;
	bool progress_known;
	unsigned percent_done{};

private:
	void update_time();
	void discard_time();
	void display();

	HANDLE h_scr{};
	std::wstring con_title;
	std::chrono::steady_clock::time_point time_cnt;
	std::chrono::steady_clock::duration time_total{}, time_update;
	bool paused{};
	bool low_priority{};
	DWORD initial_priority{};
	bool confirm_esc{};
};

class ProgressSuspend: NonCopyable
{
public:
	explicit ProgressSuspend(ProgressMonitor& progress):
		progress(progress)
	{
		progress.update_time();
	}
	~ProgressSuspend()
	{
		progress.discard_time();
	}

private:
	ProgressMonitor& progress;
};

void retry_or_ignore_error(const Error& error, bool& ignore, bool& ignore_errors, ErrorLog& error_log, ProgressMonitor& progress, bool can_retry, bool can_ignore);

enum OverwriteAction { oaAsk, oaOverwrite, oaSkip, oaRename, oaAppend, oaOverwriteCase };

struct OpenOptions
{
	std::wstring arc_path;
	bool detect{};
	ArcTypes arc_types;
	std::wstring password;
	int* open_password_len{};
	bool recursive_panel{};
	char delete_on_close{};
};

struct ExtractOptions
{
	std::wstring dst_dir;
	bool ignore_errors;
	OverwriteAction overwrite;
	TriState move_files;
	std::wstring password;
	TriState separate_dir;
	bool delete_archive;
	bool disable_delete_archive;
	TriState open_dir;
	ExtractOptions();
};

struct SfxVersionInfo
{
	std::wstring version;
	std::wstring comments;
	std::wstring company_name;
	std::wstring file_description;
	std::wstring legal_copyright;
	std::wstring product_name;
};

struct SfxInstallConfig
{
	std::wstring title;
	std::wstring begin_prompt;
	std::wstring progress;
	std::wstring run_program;
	std::wstring directory;
	std::wstring execute_file;
	std::wstring execute_parameters;
};

struct SfxOptions
{
	std::wstring name;
	bool replace_icon{};
	std::wstring icon_path;
	bool replace_version{};
	SfxVersionInfo ver_info;
	bool append_install_config{};
	SfxInstallConfig install_config;
};

struct ProfileOptions
{
	ProfileOptions();

	ArcType arc_type;
	unsigned level{5};
	std::wstring levels; // format=level;...
	std::wstring method;
	bool solid{true};
	std::wstring password;
	bool encrypt{};
	TriState encrypt_header{ triUndef };
	bool create_sfx{};
	SfxOptions sfx_options;
	bool enable_volumes{};
	std::wstring volume_size;
	bool move_files{};
	bool ignore_errors{};
	std::wstring advanced;
};

struct UpdateOptions: ProfileOptions
{
	std::wstring arc_path;
	bool show_password{};
	bool open_shared{};
	OverwriteAction overwrite{oaAsk};
	std::shared_ptr<Far::FileFilter> filter;
	bool append_ext{};
};

bool operator==(const ProfileOptions& o1, const ProfileOptions& o2);
bool operator==(const SfxOptions& o1, const SfxOptions& o2);

struct UpdateProfile
{
	std::wstring name;
	ProfileOptions options;
};

struct UpdateProfiles: std::vector<UpdateProfile>
{
	void load();
	void save() const;
	unsigned find_by_name(std::wstring_view name) const;
	unsigned find_by_options(const UpdateOptions& options) const;
	void sort_by_name();
	void update(std::wstring_view name, const UpdateOptions& options);
};

struct Attr
{
	std::wstring name;
	std::wstring value;
	bool ignore_value_length{};
};

using AttrList = std::list<Attr>;

unsigned calc_percent(UInt64 completed, UInt64 total);
UInt64 get_module_version(const std::wstring& file_path);
UInt64 parse_size_string(std::wstring_view str);
DWORD translate_seek_method(UInt32 seek_origin);
std::wstring expand_macros(std::wstring_view text);
std::wstring load_file(std::wstring_view file_path, unsigned* code_page = {});
std::wstring auto_rename(std::wstring_view file_path);
