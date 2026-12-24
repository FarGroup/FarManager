#pragma once

using StrIndex = unsigned short;

struct StrPos
{
	StrPos(StrIndex idx, size_t pos):
		idx(idx),
		pos(pos)
	{
	}

	StrIndex idx;
	size_t pos;
};

struct ArcFormat;

struct SigData
{
	SigData(const ByteVector& sig, const ArcFormat& fmt):
		signature(sig),
		format(fmt)
	{
	}

	const ByteVector& signature;
	const ArcFormat& format;
};

std::vector<StrPos> msearch(std::span<const unsigned char> data, const std::vector<SigData>& str_list, bool eof);
