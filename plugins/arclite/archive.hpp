#pragma once

#include "common.hpp"
#include "comutils.hpp"
#include "sysutils.hpp"

extern const ArcType c_7z;
extern const ArcType c_zip;
extern const ArcType c_bzip2;
extern const ArcType c_gzip;
extern const ArcType c_xz;
extern const ArcType c_iso;
extern const ArcType c_udf;
extern const ArcType c_rar;
extern const ArcType c_split;
extern const ArcType c_wim;
extern const ArcType c_tar;
extern const ArcType c_SWFc;
extern const ArcType c_dmg;
//
extern const ArcType c_hfs;
extern const ArcType c_fat;
extern const ArcType c_ntfs;
extern const ArcType c_ext4;
extern const ArcType c_apfs;
extern const ArcType c_mbr;
extern const ArcType c_gpt;
//
extern const ArcType c_xfat;

extern const std::wstring_view
	// pseudo method
	c_method_copy,
	// standard 7z methods
	c_method_lzma,
	c_method_lzma2,
	c_method_ppmd,
	c_method_deflate,
	c_method_deflate64;

extern const UInt64 c_min_volume_size;

extern const std::wstring_view
	c_sfx_ext,
	c_volume_ext;

struct ICompressCodecsInfo;

struct ArcLib
{
	HRESULT get_prop(UInt32 index, PROPID prop_id, PROPVARIANT* prop) const;
	HRESULT get_bool_prop(UInt32 index, PROPID prop_id, bool& value) const;
	HRESULT get_uint_prop(UInt32 index, PROPID prop_id, UInt32& value) const;
	HRESULT get_string_prop(UInt32 index, PROPID prop_id, std::wstring& value) const;
	HRESULT get_bytes_prop(UInt32 index, PROPID prop_id, ByteVector& value) const;

	HMODULE h_module;
	UInt64 version;
	std::wstring module_path;
	Func_CreateObject CreateObject;
	Func_GetNumberOfMethods GetNumberOfMethods;
	Func_GetMethodProperty GetMethodProperty;
	Func_GetNumberOfFormats GetNumberOfFormats;
	Func_GetHandlerProperty GetHandlerProperty;
	Func_GetHandlerProperty2 GetHandlerProperty2;
	Func_SetCodecs SetCodecs;
	Func_CreateDecoder CreateDecoder;
	Func_CreateEncoder CreateEncoder;
	Func_GetIsArc GetIsArc;
	ComObject<IHashers> ComHashers;
};

struct ArcFormat
{
	bool Flags_KeepName() const { return (Flags & NArcInfoFlags::kKeepName) != 0; }
	bool Flags_FindSignature() const { return (Flags & NArcInfoFlags::kFindSignature) != 0; }

	bool Flags_AltStreams() const { return (Flags & NArcInfoFlags::kAltStreams) != 0; }
	bool Flags_NtSecure() const { return (Flags & NArcInfoFlags::kNtSecure) != 0; }
	bool Flags_SymLinks() const { return (Flags & NArcInfoFlags::kSymLinks) != 0; }
	bool Flags_HardLinks() const { return (Flags & NArcInfoFlags::kHardLinks) != 0; }

	bool Flags_UseGlobalOffset() const { return (Flags & NArcInfoFlags::kUseGlobalOffset) != 0; }
	bool Flags_StartOpen() const { return (Flags & NArcInfoFlags::kStartOpen) != 0; }
	bool Flags_BackwardOpen() const { return (Flags & NArcInfoFlags::kBackwardOpen) != 0; }
	bool Flags_PreArc() const { return (Flags & NArcInfoFlags::kPreArc) != 0; }
	bool Flags_PureStartOpen() const { return (Flags & NArcInfoFlags::kPureStartOpen) != 0; }
	bool Flags_ByExtOnlyOpen() const { return (Flags & NArcInfoFlags::kByExtOnlyOpen) != 0; }

	std::wstring name;
	bool updatable{};
	std::list<std::wstring> extension_list;
	std::map<std::wstring, std::wstring> nested_ext_mapping;
	std::wstring default_extension() const;

	UInt32 Flags{};
	bool NewInterface{};

	UInt32 SignatureOffset{};
	std::vector<ByteVector> Signatures;

	int lib_index{ -1 };
	UInt32 FormatIndex{};
	ByteVector ClassID;

	Func_IsArc IsArc{};
};

using ArcLibs = std::vector<ArcLib>;

struct CDllCodecInfo
{
	unsigned LibIndex;
	UInt32 CodecIndex;
	UInt32 CodecId;
	bool EncoderIsAssigned;
	bool DecoderIsAssigned;
	CLSID Encoder;
	CLSID Decoder;
	std::wstring Name;
};

using ArcCodecs = std::vector<CDllCodecInfo>;

struct CDllHasherInfo
{
	unsigned LibIndex;
	UInt32 HasherIndex;
};

using ArcHashers = std::vector<CDllHasherInfo>;

class ArcFormats: public std::map<ArcType, ArcFormat>
{
public:
	ArcTypes get_arc_types() const;
	ArcTypes find_by_name(std::wstring_view name) const;
	ArcTypes find_by_ext(std::wstring_view ext) const;
};

struct SfxModule
{
	std::wstring description() const;
	bool all_codecs() const;
	bool install_config() const;

	std::wstring path;
};

class SfxModules: public std::vector<SfxModule>
{
public:
	uintptr_t find_by_name(std::wstring_view name) const;
};

class MyCompressCodecsInfo;

class ArcAPI
{
public:
	static const ArcLibs& libs()
	{
		return get()->arc_libs;
	}

	static const ArcFormats& formats()
	{
		return get()->arc_formats;
	}

	static const ArcCodecs& codecs()
	{
		return get()->arc_codecs;
	}

	static size_t Count7zCodecs()
	{
		return get()->n_7z_codecs;
	}

	static const ArcHashers& hashers()
	{
		return get()->arc_hashers;
	}

	static const SfxModules& sfx()
	{
		return get()->sfx_modules;
	}

	static void create_in_archive(const ArcType& arc_type, IInArchive** in_arc);
	static void create_out_archive(const ArcType& arc_type, IOutArchive** out_arc);
	static void free();

	static bool is_single_file_format(const ArcType& arc_ty)
	{
		return arc_ty == c_bzip2 || arc_ty == c_gzip || arc_ty == c_xz || arc_ty == c_SWFc;
	}

private:
	~ArcAPI();

	static ArcAPI* get();

	void load_libs(std::wstring_view path);
	void load_codecs(std::wstring_view path);
	void find_sfx_modules(std::wstring_view path);
	void load();

	static ArcAPI* arc_api;
	ArcLibs arc_libs;
	size_t n_base_format_libs{};
	size_t n_format_libs{};
	ArcCodecs arc_codecs;
	size_t n_7z_codecs{};
	ArcHashers arc_hashers;
	ArcFormats arc_formats;
	SfxModules sfx_modules;
};

struct ArcFileInfo
{
	bool operator<(const ArcFileInfo& file_info) const;

	UInt32 parent{};
	std::wstring name;
	bool is_dir{};
	bool is_altstream{};
};

using FileList = std::vector<ArcFileInfo>;

const UInt32 c_root_index = -1;
const UInt32 c_dup_index = -2;

using FileIndex = std::vector<UInt32>;
using FileIndexRange = std::pair<FileIndex::const_iterator, FileIndex::const_iterator>;

struct ArcEntry
{
	ArcEntry(const ArcType& type, size_t sig_pos):
		type(type),
		sig_pos(sig_pos)
	{
	}

	ArcType type;
	size_t sig_pos;
};

using ArcEntries = std::list<ArcEntry>;

class ArcChain: public std::list<ArcEntry>
{
public:
	std::wstring to_string() const;
};

class Archive;
using Archives = std::vector<std::shared_ptr<Archive>>;

class Archive: public std::enable_shared_from_this<Archive>
{
	// open
	ComObject<IInArchive> in_arc;
	UInt32 error_flags{}, warning_flags{};
	std::wstring error_text, warning_text;
	IInStream* base_stream{};
	UInt64 get_physize() const;
	UInt64 archive_filesize() const;
	UInt64 get_skip_header(IInStream* stream, const ArcType& type) const;
	static ArcEntries detect(const Byte* buffer, UInt32 size, bool eof, std::wstring_view file_ext, const ArcTypes& arc_types, IInStream* stream);
	static void open(const OpenOptions& options, Archives& archives);
public:
	std::shared_ptr<Archive> parent;
	static unsigned max_check_size;
	std::wstring arc_path;
	FindData arc_info{};
	std::set<std::wstring> volume_names;
	ArcChain arc_chain;
	std::wstring arc_dir() const
	{
		return extract_file_path(arc_path);
	}

	std::wstring arc_name() const
	{
		const auto name = extract_file_name(arc_path);
		return name.empty()? arc_path : name;
	}

	static std::unique_ptr<Archives> open(const OpenOptions& options);
	void close();
	bool open(IInStream* stream, const ArcType& type, bool allow_tail = false);
	void reopen();
	bool is_open() const
	{
		return in_arc != nullptr;
	}

	bool updatable() const
	{
		return arc_chain.size() == 1 && ArcAPI::formats().at(arc_chain.back().type).updatable;
	}

	bool is_pure_7z() const
	{
		return arc_chain.size() == 1 && arc_chain.back().type == c_7z && arc_chain.back().sig_pos == 0;
	}

	HRESULT copy_prologue(IOutStream* out_stream) const;

	// archive contents
	UInt32 m_num_indices{};
	FileList file_list;
	FileIndex file_list_index;
	void make_index();
	UInt32 find_dir(std::wstring_view path);
	FileIndexRange get_dir_list(UInt32 dir_index);
	bool get_stream(UInt32 index, IInStream** stream) const;
	std::wstring get_path(UInt32 index);
	FindData get_file_info(UInt32 index);
	bool get_main_file(UInt32& index) const;
	DWORD get_attr(UInt32 index) const;
	UInt64 get_size(UInt32 index) const;
	UInt64 get_psize(UInt32 index) const;
	FILETIME get_ctime(UInt32 index) const;
	FILETIME get_mtime(UInt32 index) const;
	FILETIME get_atime(UInt32 index) const;
	FILETIME get_chtime(UInt32 index) const;
	unsigned get_crc(UInt32 index) const;
	bool get_anti(UInt32 index) const;
	bool get_isaltstream(UInt32 index) const;

	UInt64 get_offset(UInt32 index) const;
	//std::wstring get_filesystem(UInt32 index) const;

	void read_open_results();
	std::list<std::wstring> get_open_errors() const;
	std::list<std::wstring> get_open_warnings() const;

	// extract
private:
	std::wstring get_default_name() const;
	void prepare_dst_dir(std::wstring_view path);
	void prepare_test(UInt32 file_index, std::list<UInt32>& indices);
public:
	void extract(UInt32 src_dir_index, const std::vector<UInt32>& src_indices, const ExtractOptions& options, std::shared_ptr<ErrorLog> error_log, std::vector<UInt32>* extracted_indices = {});
	void test(UInt32 src_dir_index, const std::vector<UInt32>& src_indices);
	void delete_archive() const;

	// create & update archive
private:
	std::wstring get_temp_file_name() const;
	void set_properties(IOutArchive* out_arc, const UpdateOptions& options) const;
public:
	unsigned m_level{};
	std::wstring m_method;
	bool m_solid{};
	bool m_encrypted{};
	std::wstring m_password;
	int m_open_password{};
	bool m_update_props_defined{};
	bool m_has_crc{};
	void load_update_props(const ArcType& arc_type);
	void create(std::wstring_view src_dir, const std::vector<std::wstring>& file_names, const UpdateOptions& options, const std::shared_ptr<ErrorLog>& error_log);
	void update(std::wstring_view src_dir, const std::vector<std::wstring>& file_names, std::wstring_view dst_dir, const UpdateOptions& options, const std::shared_ptr<ErrorLog>& error_log);
	void create_dir(std::wstring_view dir_name, std::wstring_view dst_dir);

	// delete files in archive
private:
	void enum_deleted_indices(UInt32 file_index, std::vector<UInt32>& indices);
public:
	void delete_files(const std::vector<UInt32>& src_indices);

	// attributes
private:
	void load_arc_attr();
public:
	AttrList arc_attr;
	AttrList get_attr_list(UInt32 item_index) const;
};
