#include "msg.hpp"
#include "utils.hpp"
#include "sysutils.hpp"
#include "farutils.hpp"
#include "common.hpp"
#include "ui.hpp"
#include "archive.hpp"

class ArchiveFileDeleterProgress: public ProgressMonitor
{
public:
	ArchiveFileDeleterProgress():
		ProgressMonitor(Far::get_msg(MSG_PROGRESS_UPDATE))
	{
	}

	void update_total(UInt64 total_value)
	{
		total = total_value;
		update_ui();
	}

	void update_completed(UInt64 completed_value)
	{
		completed = completed_value;
		update_ui();
	}

private:
	void do_update_ui() override
	{
		const unsigned c_width = 60;

		if (total == 0)
			percent_done = 0;
		else
			percent_done = al_round(static_cast<double>(completed) * 100.0 / static_cast<double>(total));
		if (percent_done > 100)
			percent_done = 100;

		UInt64 speed;
		if (time_elapsed() == 0s)
			speed = 0;
		else
			speed = al_round(static_cast<double>(completed) / std::chrono::duration<double>(time_elapsed()).count());

		std::wostringstream st;
		st << std::setw(7) << format_data_size(completed, get_size_suffixes()) << L" / "sv << format_data_size(total, get_size_suffixes()) << L" @ "sv << std::setw(9) << format_data_size(speed, get_speed_suffixes()) << L'\n';
		st << Far::get_progress_bar_str(c_width, percent_done, 100) << L'\n';
		progress_text = st.str();
	}

	UInt64 total{};
	UInt64 completed{};
};

class ArchiveFileDeleterStream: public IOutStream, public ComBase, File
{
public:
	ArchiveFileDeleterStream(const std::wstring_view file_path, const std::shared_ptr<ProgressMonitor>& progress):
		progress(progress)
	{
		RETRY_OR_IGNORE_BEGIN
			open(file_path, GENERIC_WRITE, FILE_SHARE_READ, CREATE_ALWAYS, 0);
		RETRY_END(*progress)
	}

	UNKNOWN_IMPL_BEGIN
		UNKNOWN_IMPL_ITF(ISequentialOutStream)
		UNKNOWN_IMPL_ITF(IOutStream)
	UNKNOWN_IMPL_END

	STDMETHODIMP Write(const void* data, UInt32 size, UInt32* processedSize) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			if (processedSize)
				*processedSize = 0;
			unsigned size_written;
			RETRY_OR_IGNORE_BEGIN
				size_written = static_cast<unsigned>(write(data, size));
			RETRY_END(*progress)
			if (processedSize)
				*processedSize = size_written;
			return S_OK;
		COM_ERROR_HANDLER_END
	}

	STDMETHODIMP Seek(Int64 offset, UInt32 seekOrigin, UInt64* newPosition) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			if (newPosition)
				*newPosition = 0;
			UInt64 new_position = set_pos(offset, translate_seek_method(seekOrigin));
			if (newPosition)
				*newPosition = new_position;
			return S_OK;
		COM_ERROR_HANDLER_END
	}
	STDMETHODIMP SetSize(UInt64 newSize) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			RETRY_OR_IGNORE_BEGIN
				set_pos(newSize, FILE_BEGIN);
				set_end();
			RETRY_END(*progress)
			return S_OK;
		COM_ERROR_HANDLER_END
	}

	using File::copy_ctime_from;

private:
	std::shared_ptr<ProgressMonitor> progress;
};

class ArchiveFileDeleter: public IArchiveUpdateCallback, public ComBase
{
public:
	ArchiveFileDeleter(const std::vector<UInt32>& new_indices, const std::shared_ptr<ArchiveFileDeleterProgress>& progress):
		new_indices(new_indices),
		progress(progress)
	{
	}

	UNKNOWN_IMPL_BEGIN
		UNKNOWN_IMPL_ITF(IProgress)
		UNKNOWN_IMPL_ITF(IArchiveUpdateCallback)
	UNKNOWN_IMPL_END

	STDMETHODIMP SetTotal(UInt64 total) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			progress->update_total(total);
			return S_OK;
		COM_ERROR_HANDLER_END
	}
	STDMETHODIMP SetCompleted(const UInt64* completeValue) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			if (completeValue)
				progress->update_completed(*completeValue);
			return S_OK;
		COM_ERROR_HANDLER_END
	}

	STDMETHODIMP GetUpdateItemInfo(UInt32 index, Int32* newData, Int32* newProperties, UInt32* indexInArchive) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			*newData = 0;
			*newProperties = 0;
			*indexInArchive = new_indices[index];
			return S_OK;
		COM_ERROR_HANDLER_END
	}
	STDMETHODIMP GetProperty(UInt32 index, PROPID propID, PROPVARIANT* value) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			PropVariant prop;
			prop.detach(value);
			return S_OK;
		COM_ERROR_HANDLER_END
	}
	STDMETHODIMP GetStream(UInt32 index, ISequentialInStream** inStream) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			*inStream = {};
			return S_OK;
		COM_ERROR_HANDLER_END
	}
	STDMETHODIMP SetOperationResult(Int32 operationResult) noexcept override
	{
		COM_ERROR_HANDLER_BEGIN
			return S_OK;
		COM_ERROR_HANDLER_END
	}

private:
	std::vector<UInt32> new_indices;
	std::shared_ptr<ArchiveFileDeleterProgress> progress;
};


void Archive::enum_deleted_indices(UInt32 file_index, std::vector<UInt32>& indices)
{
	const ArcFileInfo& file_info = file_list[file_index];
	indices.push_back(file_index);
	if (file_info.is_dir)
	{
		FileIndexRange dir_list = get_dir_list(file_index);

		for (const auto& item: std::span(dir_list.first, dir_list.second))
			enum_deleted_indices(item, indices);
	}
}

void Archive::delete_files(const std::vector<UInt32>& src_indices)
{
	std::vector<UInt32> deleted_indices;
	deleted_indices.reserve(file_list.size());

	for (const auto& src_index: src_indices)
		enum_deleted_indices(src_index, deleted_indices);

	std::ranges::sort(deleted_indices);

	std::vector<UInt32> file_indices;
	file_indices.reserve(m_num_indices);
	for (UInt32 i = 0; i != m_num_indices; ++i)
		file_indices.push_back(i);

	std::vector<UInt32> new_indices;
	new_indices.reserve(m_num_indices);
	std::ranges::set_difference(file_indices, deleted_indices, std::back_inserter(new_indices));

	const auto temp_arc_name = get_temp_file_name();
	try
	{
		ComObject<IOutArchive> out_arc;
		CHECK_COM(in_arc->QueryInterface(IID_IOutArchive, reinterpret_cast<void**>(&out_arc)));

		const auto progress = std::make_shared<ArchiveFileDeleterProgress>();
		ComObject deleter(new ArchiveFileDeleter(new_indices, progress));
		ComObject update_stream(new ArchiveFileDeleterStream(temp_arc_name, progress));

		COM_ERROR_CHECK(copy_prologue(update_stream));
		COM_ERROR_CHECK(out_arc->UpdateItems(update_stream, static_cast<UInt32>(new_indices.size()), deleter));
		update_stream->copy_ctime_from(arc_path);

		close();
		update_stream.Release();
		File::move_file(temp_arc_name, arc_path, MOVEFILE_REPLACE_EXISTING);
	}
	catch (...)
	{
		File::delete_file_nt(temp_arc_name);
		throw;
	}

	reopen();
}
