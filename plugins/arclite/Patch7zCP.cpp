#include "sysutils.hpp"

static UINT orig_oemCP = 0, orig_ansiCP = 0;
static UINT over_oemCP = 0, over_ansiCP = 0;
static bool patched_7z_dll = false;

struct patched
{
	static UINT WINAPI GetOEMCP()
	{
		return over_oemCP;
	}

	static UINT WINAPI GetACP()
	{
		return over_ansiCP;
	}

	static UINT normalize_cp(UINT cp)
	{
		if (cp == CP_OEMCP)
			return over_oemCP;

		if (cp == CP_ACP || cp == CP_THREAD_ACP)
			return over_ansiCP;

		return cp;
	}

	static int WINAPI MultiByteToWideChar(UINT cp, DWORD flags, LPCCH lpMultiByte, int cbMultiByte, LPWSTR lpWide, int cchWide)
	{
		return ::MultiByteToWideChar(normalize_cp(cp), flags, lpMultiByte, cbMultiByte, lpWide, cchWide);
	}

	static int WINAPI WideCharToMultiByte(UINT cp, DWORD flags, LPCWCH lpWide, int cchWide, LPSTR lpMultiByte, int cbMultiByte, LPCCH lpDef, LPBOOL lpUsedDef)
	{
		return ::WideCharToMultiByte(normalize_cp(cp), flags, lpWide, cchWide, lpMultiByte, cbMultiByte, lpDef, lpUsedDef);
	}
};

using PCImgThunkData = const IMAGE_THUNK_DATA*;
using RVA = DWORD;

static PIMAGE_NT_HEADERS WINAPI PinhFromImageBase(HMODULE hmod)
{
	return reinterpret_cast<PIMAGE_NT_HEADERS>(reinterpret_cast<PBYTE>(hmod) + reinterpret_cast<PIMAGE_DOS_HEADER>(hmod)->e_lfanew);
}

template<class X>
X PFromRva(HMODULE m, RVA rva)
{
	return reinterpret_cast<X>(reinterpret_cast<PBYTE>(m) + rva);
}

static unsigned CountOfImports(PCImgThunkData pitdBase)
{
	unsigned cRet = 0;
	PCImgThunkData pitd = pitdBase;
	while (pitd->u1.Function)
	{
		++pitd;
		++cRet;
	}
	return cRet;
}

static bool patch_IAT(void** ppIAT, void* pf)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (!VirtualQuery(ppIAT, &mbi, sizeof(mbi)))
		return false;

	DWORD prot;

	switch (mbi.Protect)
	{
	case PAGE_READWRITE:
	case PAGE_EXECUTE_READWRITE:
		*ppIAT = pf;
		return true;

	case PAGE_READONLY:
		prot = PAGE_READWRITE;
		break;

	default: // PAGE_EXECUTE, PAGE_EXECUTE_READ
		prot = PAGE_EXECUTE_READWRITE;
		break;
	}

	if (!VirtualProtect(mbi.BaseAddress, mbi.RegionSize, prot, &prot))
		return false;

	*ppIAT = pf;

	VirtualProtect(mbi.BaseAddress, mbi.RegionSize, mbi.Protect, &prot);
	return true;
}

enum class status
{
	patched,
	failed,
	dll_not_loaded,
};

static status patch_7z_dll()
{
	const auto hm = GetModuleHandle(L"7z.dll");
	if (!hm)
		return status::dll_not_loaded;

	auto pinh = PinhFromImageBase(hm);
	if (pinh->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size <= 0)
		return status::failed;

	int n_patched = 0;
	auto pid = PFromRva<PIMAGE_IMPORT_DESCRIPTOR>(hm, pinh->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);

	while (pid->OriginalFirstThunk)
	{
		const auto szDllCur = PFromRva<LPCSTR>(hm, pid->Name);
		if (!lstrcmpiA(szDllCur, "kernel32.dll"))
		{
			const auto pINT = PFromRva<PCImgThunkData>(hm, pid->OriginalFirstThunk);
			auto ppfnIATEntry = PFromRva<FARPROC*>(hm, pid->FirstThunk);
			const auto ppfnIATEntryMax = ppfnIATEntry + CountOfImports(reinterpret_cast<PCImgThunkData>(ppfnIATEntry));

			for (unsigned iIAT = 0; ppfnIATEntry < ppfnIATEntryMax; ++ppfnIATEntry, ++iIAT)
			{
				PCImgThunkData pitd = pINT + iIAT;
				if (IMAGE_SNAP_BY_ORDINAL(pitd->u1.Ordinal))
					continue;

				const auto func = static_cast<LPCSTR>(PFromRva<PIMAGE_IMPORT_BY_NAME>(hm, static_cast<RVA>(static_cast<UINT_PTR>(pitd->u1.AddressOfData)))->Name);
				void* pf{};
				if (!strcmp(func, "GetOEMCP"))
					pf = reinterpret_cast<void*>(patched::GetOEMCP);
				else if (!strcmp(func, "GetACP"))
					pf = reinterpret_cast<void*>(patched::GetACP);
				else if (!strcmp(func, "MultiByteToWideChar"))
					pf = reinterpret_cast<void*>(patched::MultiByteToWideChar);
				else if (!strcmp(func, "WideCharToMultiByte"))
					pf = reinterpret_cast<void*>(patched::WideCharToMultiByte);

				if (pf && patch_IAT(reinterpret_cast<void**>(ppfnIATEntry), pf))
					++n_patched;
			}
		}
		++pid;
	}

	return n_patched? status::patched : status::failed;
}

static bool is_valid_cp(UINT cp)
{
	CPINFO cpinfo;
	return cp > CP_THREAD_ACP && GetCPInfo(cp, &cpinfo) != FALSE;
}

void Patch7zCP::SetCP(UINT oemCP, UINT ansiCP)
{
	if (orig_oemCP == 0)
		orig_oemCP = over_oemCP = GetOEMCP();

	if (orig_ansiCP == 0)
		orig_ansiCP = over_ansiCP = GetACP();

	if (!is_valid_cp(oemCP))
		oemCP = orig_oemCP;

	if (!is_valid_cp(ansiCP))
		ansiCP = orig_ansiCP;

	over_oemCP = oemCP;
	over_ansiCP = ansiCP;

	if (!patched_7z_dll && (orig_oemCP != oemCP || orig_ansiCP != ansiCP))
	{
		if (patch_7z_dll() != status::dll_not_loaded)
			patched_7z_dll = true;
	}
}
