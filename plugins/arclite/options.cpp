#include "utils.hpp"
#include "sysutils.hpp"
#include "farutils.hpp"
#include "common.hpp"
#include "archive.hpp"
#include "options.hpp"
#include "SimpleXML.hpp"

#include <string_utils.hpp>

using Rt = SimpleXML::cbRet;

static const auto
	codecs_v = "Codecs.7z"sv,
	default_v = "Options"sv;

static const auto
	max_check_size_v = "max_check_size"sv,
	correct_name_mode_v = "correct_name_mode"sv,
	qs_by_default_v = "qs_by_default"sv,
	strict_case_v = "strict_case"sv;

static const auto
	range_v = "range"sv,
	std_v = "std"sv,
	bcj_v = "bcj"sv,
	adv_v = "adv"sv,
	true_v = "true"sv;

static std::wstring utf8_to_wstring(const std::string_view view)
{
	auto nw = MultiByteToWideChar(CP_UTF8, 0, view.data(), static_cast<int>(view.size()), {}, 0);
	if (nw <= 0)
		return {};

	std::wstring ret(static_cast<size_t>(nw), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, view.data(), static_cast<int>(view.size()), &ret.front(), nw);
	return ret;
}

static void parse_uints(const std::string_view view, unsigned* p1, unsigned* p2 = {}, unsigned* p3 = {}, unsigned* p4 = {}, unsigned* p5 = {})
{
	unsigned* pointers[] = { p1, p2, p3, p4, p5 };
	const char* ps = view.data(), * pe = view.data() + view.size();
	for (auto pu: pointers)
	{
		if (!pu)
			break;
		while (ps < pe && *ps <= ' ') ++ps;
		if (ps < pe && *ps >= '0' && *ps <= '9')
		{
			char* pn = const_cast<char*>(ps);
			*pu = strtoul(ps, &pn, 0);
			ps = pn;
		}
		while (ps < pe && *ps <= ' ') ++ps;
		if (ps >= pe || (*ps != ',' && *ps != ';'))
			break;
		++ps;
	}
}

class xml_parser: public SimpleXML::IParseCallback
{
public:
	explicit xml_parser(Options& opt):
		options(opt)
	{
	}

	Rt OnTag(int top, const std::string_view* path, const std::string_view /*attrs*/) const override
	{
		if (top == 2 && path[1] == codecs_v)
		{
			codec.reset(); codec.name = utf8_to_wstring(path[2]);
		}
		return Rt::Continue;
	}

	Rt OnBody(int top, const std::string_view* path, const std::string_view /*body*/) const override
	{
		if (top == 2 && path[1] == codecs_v && !codec.name.empty())
		{
			auto i = static_cast<int>(options.codecs.size());
			while (--i >= 0)
			{
				if (codec.name == options.codecs[i].name)
					break;
			}
			if (i < 0)
				options.codecs.push_back(codec);
			else
				options.codecs[i] = codec;
		}
		return Rt::Continue;
	}

	Rt OnAttr(int top, const std::string_view* path, const std::string_view name, const std::string_view value) const override
	{
		if (top == 2 && path[1] == codecs_v)
		{
			if (name == range_v)
				parse_uints(value, &codec.minL, &codec.maxL, &codec.mod0L);
			else if (name == std_v)
				parse_uints(value, &codec.L1, &codec.L3, &codec.L5, &codec.L7, &codec.L9);
			else if (name == bcj_v)
				codec.bcj_only = value == true_v;
			else if (name == adv_v)
				codec.adv = utf8_to_wstring(value);
		}
		else if (top == 1 && path[1] == default_v)
		{
			if (name == max_check_size_v)
			{
				parse_uints(value, &options.max_check_size);
				options.loaded_from_xml.max_check_size = true;
			}
			else if (name == qs_by_default_v)
			{
				options.qs_by_default = value == true_v;
				options.loaded_from_xml.qs_by_default = true;
			}
			else if (name == strict_case_v)
			{
				options.strict_case = value == true_v;
				options.loaded_from_xml.strict_case = true;
			}
			else if (name == correct_name_mode_v)
			{
				parse_uints(value, &options.correct_name_mode);
				options.loaded_from_xml.correct_name_mode = true;
			}
		}
		return Rt::Continue;
	}

	bool parse(const std::wstring_view xml_name) const
	{
		File file;
		if (!file.open_nt(xml_name, FILE_READ_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, OPEN_EXISTING, 0))
			return false;

		UInt64 fsize = 0;
		if (!file.size_nt(fsize) || fsize <= 0 || fsize > 100ull * 1024 * 1024)
			return false;

		auto nr = static_cast<size_t>(fsize);
		auto buffer = std::make_unique<char[]>(nr);

		if (!file.read_nt(buffer.get(), nr, nr) || nr != static_cast<size_t>(fsize))
			return false;

		file.close();

		return SimpleXML::parse(buffer.get(), nr, this) == SimpleXML::parseRet::Ok;
	}

private:
	Options& options;
	mutable ExternalCodec codec;
};

static bool load_arclite_xml(Options& options)
{
	xml_parser xml(options);
	auto plugin_path = add_trailing_slash(Far::get_plugin_module_path());
	auto r1 = xml.parse(plugin_path + L"arclite.xml"sv);
	xml.parse(plugin_path + L"arclite.xml.custom"sv);
	auto profile_path = expand_env_vars(L"%FARPROFILE%"s);
	if (!profile_path.empty())
		xml.parse(add_trailing_slash(profile_path) + L"arclite.xml.custom"sv);
	return r1;
}

class OptionsKey: public Far::Settings
{
public:
	template<class Integer>
	Integer get_int(const wchar_t* name, Integer def_value)
	{
		UInt64 value;
		if (get(name, value))
			return static_cast<Integer>(value);
		else
			return def_value;
	}

	bool get_bool(const wchar_t* name, bool def_value) const
	{
		UInt64 value;
		if (get(name, value))
			return value != 0;
		else
			return def_value;
	}

	std::wstring get_str(const wchar_t* name, const std::wstring_view def_value) const
	{
		std::wstring value;
		if (get(name, value))
			return value;
		else
			return std::wstring{ def_value };
	}

	ByteVector get_binary(const wchar_t* name, const ByteVector& def_value) const
	{
		ByteVector value;
		if (get(name, value))
			return value;
		else
			return def_value;
	}

	void set_int(const wchar_t* name, uintptr_t value, uintptr_t def_value) const
	{
		if (value == def_value)
			del(name);
		else
			set(name, value);
	}

	void set_bool(const wchar_t* name, bool value, bool def_value) const
	{
		if (value == def_value)
			del(name);
		else
			set(name, value? 1 : 0);
	}

	void set_str(const wchar_t* name, const std::wstring& value, const std::wstring_view def_value) const
	{
		if (value == def_value)
			del(name);
		else
			set(name, value);
	}

	void set_binary(const wchar_t* name, const ByteVector& value, const ByteVector& def_value) const
	{
		if (value == def_value)
			del(name);
		else
			set(name, value.data(), value.size());
	}
};

Options g_options;

static void load_sfx_options(const OptionsKey& key, SfxOptions& sfx_options)
{
	SfxOptions def_sfx_options;
#define GET_VALUE(name, type) sfx_options.name = key.get_##type(L"sfx." L###name, def_sfx_options.name)
	GET_VALUE(name, str);
	GET_VALUE(replace_icon, bool);
	GET_VALUE(icon_path, str);
	GET_VALUE(replace_version, bool);
	GET_VALUE(ver_info.version, str);
	GET_VALUE(ver_info.comments, str);
	GET_VALUE(ver_info.company_name, str);
	GET_VALUE(ver_info.file_description, str);
	GET_VALUE(ver_info.legal_copyright, str);
	GET_VALUE(ver_info.product_name, str);
	GET_VALUE(append_install_config, bool);
	GET_VALUE(install_config.title, str);
	GET_VALUE(install_config.begin_prompt, str);
	GET_VALUE(install_config.progress, str);
	GET_VALUE(install_config.run_program, str);
	GET_VALUE(install_config.directory, str);
	GET_VALUE(install_config.execute_file, str);
	GET_VALUE(install_config.execute_parameters, str);
#undef GET_VALUE
}

static void save_sfx_options(const OptionsKey& key, const SfxOptions& sfx_options)
{
	SfxOptions def_sfx_options;
#define SET_VALUE(name, type) key.set_##type(L"sfx." L###name, sfx_options.name, def_sfx_options.name)
	SET_VALUE(name, str);
	SET_VALUE(replace_icon, bool);
	SET_VALUE(icon_path, str);
	SET_VALUE(replace_version, bool);
	SET_VALUE(ver_info.version, str);
	SET_VALUE(ver_info.comments, str);
	SET_VALUE(ver_info.company_name, str);
	SET_VALUE(ver_info.file_description, str);
	SET_VALUE(ver_info.legal_copyright, str);
	SET_VALUE(ver_info.product_name, str);
	SET_VALUE(append_install_config, bool);
	SET_VALUE(install_config.title, str);
	SET_VALUE(install_config.begin_prompt, str);
	SET_VALUE(install_config.progress, str);
	SET_VALUE(install_config.run_program, str);
	SET_VALUE(install_config.directory, str);
	SET_VALUE(install_config.execute_file, str);
	SET_VALUE(install_config.execute_parameters, str);
#undef SET_VALUE
}

void Options::load()
{
	OptionsKey key;
	key.create();
	Options def_options;
	load_arclite_xml(*this);
#define GET_VALUE(name, type) name = key.get_##type(L###name, def_options.name)
#define GET_VALUE_XML(name, type) if (!loaded_from_xml.name) GET_VALUE(name, type)
	GET_VALUE(handle_create, bool);
	GET_VALUE(handle_commands, bool);
	GET_VALUE(plugin_prefix, str);
	GET_VALUE_XML(max_check_size, int);
	GET_VALUE(extract_ignore_errors, bool);
	GET_VALUE(extract_overwrite, int);
	GET_VALUE(extract_separate_dir, int);
	GET_VALUE(extract_open_dir, bool);
	GET_VALUE(update_arc_format_name, str);
	GET_VALUE(update_level, int);
	GET_VALUE(update_levels, str);
	GET_VALUE(update_method, str);
	GET_VALUE(update_solid, bool);
	GET_VALUE(update_advanced, str);
	GET_VALUE(update_encrypt, bool);
	GET_VALUE(update_show_password, bool);
	GET_VALUE(update_encrypt_header, int);
	GET_VALUE(update_password, str);
	GET_VALUE(update_create_sfx, bool);
	load_sfx_options(key, update_sfx_options);
	GET_VALUE(update_enable_volumes, bool);
	GET_VALUE(update_volume_size, str);
	GET_VALUE(update_move_files, bool);
	GET_VALUE(update_ignore_errors, bool);
	GET_VALUE(update_overwrite, int);
	GET_VALUE(update_append_ext, bool);
	GET_VALUE(own_panel_view_mode, bool);
	GET_VALUE(panel_view_mode, int);
	GET_VALUE(panel_sort_mode, int);
	GET_VALUE(panel_reverse_sort, bool);
	GET_VALUE(use_include_masks, bool);
	GET_VALUE(include_masks, str);
	GET_VALUE(use_exclude_masks, bool);
	GET_VALUE(exclude_masks, str);
	GET_VALUE(pgdn_masks, bool);
	GET_VALUE(use_enabled_formats, bool);
	GET_VALUE(enabled_formats, str);
	GET_VALUE(use_disabled_formats, bool);
	GET_VALUE(disabled_formats, str);
	GET_VALUE(pgdn_formats, bool);
	GET_VALUE(saveCP, bool);
	GET_VALUE(oemCP, int);
	GET_VALUE(ansiCP, int);
	GET_VALUE_XML(correct_name_mode, int);
	GET_VALUE_XML(qs_by_default, bool);
	GET_VALUE_XML(strict_case, bool);
#undef GET_VALUE
#undef GET_VALUE_XML
}

void Options::save() const
{
	OptionsKey key;
	key.create();
	Options def_options;
#define SET_VALUE(name, type) key.set_##type(L###name, name, def_options.name)
#define SET_VALUE_XML(name, type) if (!loaded_from_xml.name) SET_VALUE(name, type)
	SET_VALUE(handle_create, bool);
	SET_VALUE(handle_commands, bool);
	SET_VALUE(plugin_prefix, str);
	SET_VALUE_XML(max_check_size, int);
	SET_VALUE(extract_ignore_errors, bool);
	SET_VALUE(extract_overwrite, int);
	SET_VALUE(extract_separate_dir, int);
	SET_VALUE(extract_open_dir, bool);
	SET_VALUE(update_arc_format_name, str);
	SET_VALUE(update_level, int);
	SET_VALUE(update_levels, str);
	SET_VALUE(update_method, str);
	SET_VALUE(update_solid, bool);
	SET_VALUE(update_advanced, str);
	SET_VALUE(update_encrypt, bool);
	SET_VALUE(update_show_password, bool);
	SET_VALUE(update_encrypt_header, int);
	SET_VALUE(update_password, str);
	SET_VALUE(update_create_sfx, bool);
	save_sfx_options(key, update_sfx_options);
	SET_VALUE(update_enable_volumes, bool);
	SET_VALUE(update_volume_size, str);
	SET_VALUE(update_move_files, bool);
	SET_VALUE(update_ignore_errors, bool);
	SET_VALUE(update_overwrite, int);
	SET_VALUE(update_append_ext, bool);
	SET_VALUE(own_panel_view_mode, bool);
	SET_VALUE(panel_view_mode, int);
	SET_VALUE(panel_sort_mode, int);
	SET_VALUE(panel_reverse_sort, bool);
	SET_VALUE(use_include_masks, bool);
	SET_VALUE(include_masks, str);
	SET_VALUE(use_exclude_masks, bool);
	SET_VALUE(exclude_masks, str);
	SET_VALUE(pgdn_masks, bool);
	SET_VALUE(use_enabled_formats, bool);
	SET_VALUE(enabled_formats, str);
	SET_VALUE(use_disabled_formats, bool);
	SET_VALUE(disabled_formats, str);
	SET_VALUE(pgdn_formats, bool);
	SET_VALUE(saveCP, bool);
	if (saveCP)
	{
		SET_VALUE(oemCP, int);
		SET_VALUE(ansiCP, int);
	}
	SET_VALUE_XML(correct_name_mode, int);
	SET_VALUE_XML(qs_by_default, bool);
	SET_VALUE_XML(strict_case, bool);
#undef SET_VALUE
#undef SET_VALUE_XML
}


UpdateProfiles g_profiles;

const std::wstring_view
	c_profiles_key_name = L"profiles"sv;

static std::wstring get_profile_key_name(const std::wstring_view name)
{
	return add_trailing_slash(c_profiles_key_name) + name;
}

ProfileOptions::ProfileOptions():
	arc_type(c_7z)
{
}

void UpdateProfiles::load()
{
	clear();
	OptionsKey key;
	key.create();
	key.set_dir(c_profiles_key_name);
	std::vector<std::wstring> profile_names;
	key.list_dir(profile_names);
	ProfileOptions def_profile_options;

	for (const auto& i: profile_names)
	{
		UpdateProfile profile;
		profile.name = i;
		key.set_dir(get_profile_key_name(profile.name));
#define GET_VALUE(name, type) profile.options.name = key.get_##type(L###name, def_profile_options.name)
		GET_VALUE(arc_type, binary);
		GET_VALUE(level, int);
		GET_VALUE(method, str);
		GET_VALUE(solid, bool);
		GET_VALUE(password, str);
		GET_VALUE(encrypt, bool);
		GET_VALUE(encrypt_header, int);
		GET_VALUE(create_sfx, bool);
		load_sfx_options(key, profile.options.sfx_options);
		GET_VALUE(enable_volumes, bool);
		GET_VALUE(volume_size, str);
		GET_VALUE(move_files, bool);
		GET_VALUE(ignore_errors, bool);
		GET_VALUE(advanced, str);
#undef GET_VALUE
		push_back(profile);
	}
	sort_by_name();
}

void UpdateProfiles::save() const
{
	OptionsKey key;
	key.create();
	key.set_dir(c_profiles_key_name);
	std::vector<std::wstring> profile_names;
	key.list_dir(profile_names);

	for (const auto& name: profile_names)
		key.del_dir(name.c_str());

	ProfileOptions def_profile_options;

	for (const auto& profile: *this)
	{
		key.set_dir(get_profile_key_name(profile.name));
#define SET_VALUE(name, type) key.set_##type(L###name, profile.options.name, def_profile_options.name)
		SET_VALUE(arc_type, binary);
		SET_VALUE(level, int);
		SET_VALUE(method, str);
		SET_VALUE(solid, bool);
		SET_VALUE(password, str);
		SET_VALUE(encrypt, bool);
		SET_VALUE(encrypt_header, int);
		SET_VALUE(create_sfx, bool);
		save_sfx_options(key, profile.options.sfx_options);
		SET_VALUE(enable_volumes, bool);
		SET_VALUE(volume_size, str);
		SET_VALUE(move_files, bool);
		SET_VALUE(ignore_errors, bool);
		SET_VALUE(advanced, str);
#undef SET_VALUE
	}
}

unsigned UpdateProfiles::find_by_name(const std::wstring_view name) const
{
	unsigned idx;
	for (idx = 0; idx < size() && !equal_icase(at(idx).name, name); ++idx) {}
	return idx;
}

unsigned UpdateProfiles::find_by_options(const UpdateOptions& options) const
{
	unsigned idx;
	for (idx = 0; idx < size() && at(idx).options != options; ++idx) {}
	return idx;
}

void UpdateProfiles::sort_by_name()
{
	std::ranges::sort(*this, [](const UpdateProfile& p1, const UpdateProfile& p2)
	{
		return less_icase(p1.name, p2.name);
	});
}

void UpdateProfiles::update(const std::wstring_view name, const UpdateOptions& options)
{
	unsigned name_idx = find_by_name(name);
	unsigned options_idx = find_by_options(options);
	if (name_idx < size() && options_idx < size())
	{
		at(name_idx).name = name;
		at(name_idx).options = static_cast<ProfileOptions>(options);
		if (options_idx != name_idx)
			erase(begin() + options_idx);
	}
	else if (name_idx < size())
	{
		at(name_idx).name = name;
		at(name_idx).options = static_cast<ProfileOptions>(options);
	}
	else if (options_idx < size())
	{
		at(options_idx).name = name;
		at(options_idx).options = static_cast<ProfileOptions>(options);
	}
	else
	{
		UpdateProfile new_profile;
		new_profile.name = name;
		new_profile.options = static_cast<ProfileOptions>(options);
		push_back(new_profile);
	}
	sort_by_name();
}


const wchar_t* c_copy_opened_files_option = L"CopyOpened";
const wchar_t* c_esc_confirmation_option = L"Esc";

bool get_app_option(size_t category, const wchar_t* name, bool& value)
{
	Far::Settings settings;
	if (!settings.create(true))
		return false;
	UInt64 setting_value;
	if (!settings.get(category, name, setting_value))
		return false;
	value = setting_value != 0;
	return true;
}
