/*
fileattr.cpp

Работа с атрибутами файлов
*/
/*
Copyright © 1996 Eugene Roshal
Copyright © 2000 Far Group
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.
3. The name of the authors may not be used to endorse or promote products
   derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// BUGBUG
#include "platform.headers.hpp"

// Self:
#include "fileattr.hpp"

// Internal:
#include "flink.hpp"
#include "lang.hpp"
#include "stddlg.hpp"
#include "log.hpp"

// Platform:
#include "platform.hpp"
#include "platform.fs.hpp"

// Common:
#include "common/function_ref.hpp"
#include "common/scope_exit.hpp"

// External:

//----------------------------------------------------------------------------

static auto without_ro(string_view const Name, os::fs::attributes const Attributes, function_ref<bool()> const Action)
{
	// FILE_ATTRIBUTE_SYSTEM prevents encryption
	const auto Mask = FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM;

	return [=]
	{
		if ((Attributes & Mask) && !os::fs::set_file_attributes(Name, Attributes & ~Mask))
			return false;

		SCOPE_EXIT
		{
			SCOPED_ACTION(os::last_error_guard);

			if (Attributes & Mask && !os::fs::set_file_attributes(Name, Attributes)) //BUGBUG
			{
				LOGWARNING(L"set_file_attributes({}): {}"sv, Name, os::last_error());
			}
		};

		return Action();
	};
}

void ESetFileAttributes(string_view const Name, os::fs::attributes Attributes, bool& SkipErrors)
{
	if ((Attributes & FILE_ATTRIBUTE_DIRECTORY) && (Attributes & FILE_ATTRIBUTE_TEMPORARY))
		Attributes &= ~FILE_ATTRIBUTE_TEMPORARY;

	retryable_ui_operation([&]{ return os::fs::set_file_attributes(Name, Attributes); }, Name, lng::MSetAttrCannotFor, SkipErrors);
}

static bool set_file_compression(string_view const Name, bool const State)
{
	const os::fs::file File(Name, FILE_READ_DATA | FILE_WRITE_DATA, os::fs::file_share_all, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN);
	if (!File)
		return false;

	USHORT NewState = State? COMPRESSION_FORMAT_DEFAULT : COMPRESSION_FORMAT_NONE;
	return File.IoControl(FSCTL_SET_COMPRESSION, &NewState, sizeof(NewState), nullptr, 0);
}

void ESetFileCompression(string_view const Name, bool const State, os::fs::attributes const CurrentAttributes, bool& SkipErrors)
{
	if (!!(CurrentAttributes & FILE_ATTRIBUTE_COMPRESSED) == State)
		return;

	const auto Implementation = [&]
	{
		if (State && (CurrentAttributes & FILE_ATTRIBUTE_ENCRYPTED) && !os::fs::set_file_encryption(Name, false))
			return false;

		return set_file_compression(Name, State);
	};

	retryable_ui_operation(
		without_ro(Name, CurrentAttributes, Implementation),
		Name, lng::MSetAttrCompressedCannotFor, SkipErrors);
}

void ESetFileEncryption(string_view const Name, bool const State, os::fs::attributes const CurrentAttributes, bool& SkipErrors)
{
	if (!!(CurrentAttributes & FILE_ATTRIBUTE_ENCRYPTED) == State)
		return;

	const auto Implementation = [&]
	{
		return os::fs::set_file_encryption(Name, State);
	};

	retryable_ui_operation(
		without_ro(Name, CurrentAttributes, Implementation),
		Name, lng::MSetAttrEncryptedCannotFor, SkipErrors);
}


void ESetFileTime(
	string_view const Name,
	os::chrono::time_point const LastWriteTime,
	os::chrono::time_point const CreationTime,
	os::chrono::time_point const LastAccessTime,
	os::chrono::time_point const ChangeTime,
	bool& SkipErrors)
{
	if (constexpr os::chrono::time_point Empty{};
		LastWriteTime == Empty &&
		CreationTime == Empty &&
		LastAccessTime == Empty &&
		ChangeTime == Empty
	)
		return;

	const auto Implementation = [&]
	{
		const os::fs::file File(Name, FILE_WRITE_ATTRIBUTES, os::fs::file_share_all, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT);
		if (!File)
			return false;

		return File.SetTime(CreationTime, LastAccessTime, LastWriteTime, ChangeTime);
	};

	retryable_ui_operation(
		Implementation,
		Name, lng::MSetAttrTimeCannotFor, SkipErrors);
}

static bool set_file_sparse(string_view const Name, bool const State)
{
	const os::fs::file File(Name, FILE_WRITE_DATA, os::fs::file_share_all, nullptr, OPEN_EXISTING);
	if (!File)
		return false;

	FILE_SET_SPARSE_BUFFER Buffer{ State };
	return File.IoControl(FSCTL_SET_SPARSE, &Buffer, sizeof(Buffer), nullptr, 0);
}

void ESetFileSparse(string_view const Name, bool const State, os::fs::attributes const CurrentAttributes, bool& SkipErrors)
{
	if ((CurrentAttributes & FILE_ATTRIBUTE_DIRECTORY) || !!(CurrentAttributes & FILE_ATTRIBUTE_SPARSE_FILE) == State)
		return;

	const auto Implementation = [&]
	{
		return set_file_sparse(Name, State);
	};

	retryable_ui_operation(
		without_ro(Name, CurrentAttributes, Implementation),
		Name, lng::MSetAttrSparseCannotFor, SkipErrors);
}

void ESetFileOwner(const string& Computer, string_view const Name, const string& Owner, bool& SkipErrors)
{
	retryable_ui_operation([&]{ return os::fs::set_file_owner(Name, Computer, Owner); }, Name, lng::MSetAttrOwnerCannotFor, SkipErrors);
}

void EDeleteReparsePoint(string_view const Name, os::fs::attributes const CurrentAttributes, bool& SkipErrors)
{
	if (!(CurrentAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
		return;

	retryable_ui_operation([&]{ return DeleteReparsePoint(Name); }, Name, lng::MSetAttrReparsePointCannotFor, SkipErrors);
}

void enum_attributes(function_ref<bool(os::fs::attributes, wchar_t)> const Pred)
{
	// The order and the symbols are (mostly) the same as in Windows UI and 7-zip
	constexpr wchar_t AttrMap[]
	{
		L'R', // FILE_ATTRIBUTE_READONLY
		L'H', // FILE_ATTRIBUTE_HIDDEN
		L'S', // FILE_ATTRIBUTE_SYSTEM
		L'8', // 0x00000008                           Unknown symbol, we use '8' like 7-zip (Volume label - obsolete)
		L'D', // FILE_ATTRIBUTE_DIRECTORY
		L'A', // FILE_ATTRIBUTE_ARCHIVE
		L'd', // FILE_ATTRIBUTE_DEVICE                Unknown symbol, we use 'd' like 7-zip
		L'N', // FILE_ATTRIBUTE_NORMAL
		L'T', // FILE_ATTRIBUTE_TEMPORARY
		L's', // FILE_ATTRIBUTE_SPARSE_FILE           Unknown symbol, we use 's' like 7-zip (used to be 'P' in Windows prior to 10, which repurposed 'P' for 'Pinned')
		L'L', // FILE_ATTRIBUTE_REPARSE_POINT
		L'C', // FILE_ATTRIBUTE_COMPRESSED
		L'O', // FILE_ATTRIBUTE_OFFLINE
		L'I', // FILE_ATTRIBUTE_NOT_CONTENT_INDEXED
		L'E', // FILE_ATTRIBUTE_ENCRYPTED
		L'V', // FILE_ATTRIBUTE_INTEGRITY_STREAM
		L'v', // FILE_ATTRIBUTE_VIRTUAL               Unknown symbol
		L'X', // FILE_ATTRIBUTE_NO_SCRUB_DATA
		L'‼', // FILE_ATTRIBUTE_RECALL_ON_OPEN / EA   Unknown symbol
		L'P', // FILE_ATTRIBUTE_PINNED
		L'U', // FILE_ATTRIBUTE_UNPINNED
		L'?', // 0x00200000                           Unknown symbol, not used as of 2026
		L'!', // FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS Unknown symbol
		L'?', // 0x00800000                           Unknown symbol, not used as of 2026
		L'?', // 0x01000000                           Unknown symbol, not used as of 2026
		L'?', // 0x02000000                           Unknown symbol, not used as of 2026
		L'?', // 0x04000000                           Unknown symbol, not used as of 2026
		L'?', // 0x08000000                           Unknown symbol, not used as of 2026
		L'?', // 0x10000000                           Unknown symbol, not used as of 2026
		L'B', // FILE_ATTRIBUTE_STRICTLY_SEQUENTIAL   "SMR Blob" in attrib.exe
		L'?', // 0x40000000                           Unknown symbol, not used as of 2026
		L'?', // 0x80000000                           Unknown symbol, not used as of 2026
	};

	static_assert(std::size(AttrMap) == 32);

	for (const auto& Letter: AttrMap)
	{
		if (!Pred(bit(&Letter - AttrMap), Letter))
			break;
	}
}
