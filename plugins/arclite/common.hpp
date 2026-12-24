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
	explicit ProgressMonitor(string_view progress_title, bool progress_known = true, bool lazy = true);
	virtual ~ProgressMonitor();
	void update_ui(bool force = false);
	void clean();
	std::chrono::steady_clock::duration time_elapsed();

protected:
	virtual void do_update_ui() = 0;
	bool is_single_key(const KEY_EVENT_RECORD& key_event);
	void handle_esc();

	string progress_title;
	string progress_text;
	bool progress_known;
	unsigned percent_done{};

private:
	void update_time();
	void discard_time();
	void display();

	HANDLE h_scr{};
	string con_title;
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
	string arc_path;
	bool detect{};
	ArcTypes arc_types;
	string password;
	int* open_password_len{};
	bool recursive_panel{};
	char delete_on_close{};
};

struct ExtractOptions
{
	string dst_dir;
	bool ignore_errors;
	OverwriteAction overwrite;
	TriState move_files;
	string password;
	TriState separate_dir;
	bool delete_archive;
	bool disable_delete_archive;
	TriState open_dir;
	ExtractOptions();
};

struct SfxVersionInfo
{
	string version;
	string comments;
	string company_name;
	string file_description;
	string legal_copyright;
	string product_name;
};

struct SfxInstallConfig
{
	string title;
	string begin_prompt;
	string progress;
	string run_program;
	string directory;
	string execute_file;
	string execute_parameters;
};

struct SfxOptions
{
	string name;
	bool replace_icon{};
	string icon_path;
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
	string levels; // format=level;...
	string method;
	bool solid{true};
	string password;
	bool encrypt{};
	TriState encrypt_header{ triUndef };
	bool create_sfx{};
	SfxOptions sfx_options;
	bool enable_volumes{};
	string volume_size;
	bool move_files{};
	bool ignore_errors{};
	string advanced;
};

struct UpdateOptions: ProfileOptions
{
	string arc_path;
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
	string name;
	ProfileOptions options;
};

struct UpdateProfiles: std::vector<UpdateProfile>
{
	void load();
	void save() const;
	unsigned find_by_name(string_view name) const;
	unsigned find_by_options(const UpdateOptions& options) const;
	void sort_by_name();
	void update(std::wstring_view name, const UpdateOptions& options);
};

struct Attr
{
	string name;
	string value;
	bool ignore_value_length{};
};

using AttrList = std::list<Attr>;

unsigned calc_percent(UInt64 completed, UInt64 total);
UInt64 get_module_version(const string& file_path);
UInt64 parse_size_string(string_view str);
DWORD translate_seek_method(UInt32 seek_origin);
string expand_macros(string_view text);
string load_file(string_view file_path, unsigned* code_page = {});
string auto_rename(string_view file_path);
