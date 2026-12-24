#pragma once

#include "error.hpp"

extern Error g_com_error;

#define COM_ERROR_HANDLER_BEGIN \
	try \
	{ \
		try \
		{ \

#define COM_ERROR_HANDLER_END \
		} \
		catch (const Error& e) \
		{ \
			g_com_error = e; \
		} \
		catch (const std::exception& e) \
		{ \
			g_com_error = e; \
		} \
	} \
	catch (...) \
	{ \
		g_com_error.code = E_FAIL; \
	} \
	return g_com_error.code;

#define COM_ERROR_CHECK(code) do \
	{ \
		g_com_error = Error(); \
		HRESULT __res = (code); \
		if (FAILED(__res)) \
		{ \
			if (g_com_error) \
				throw g_com_error; \
			else \
				FAIL(__res); \
		} \
	} \
	while(false)

class ComBase: public IUnknown
{
public:
	ComBase() = default;
	virtual ~ComBase() {}

protected:
	ULONG ref_cnt{};
};

#define UNKNOWN_DECL \
	STDMETHOD(QueryInterface)(REFIID riid, void** object) override; \
	STDMETHOD_(ULONG, AddRef)() override; \
	STDMETHOD_(ULONG, Release)() override;

#define UNKNOWN_IMPL_BEGIN \
	STDMETHOD(QueryInterface)(REFIID riid, void** object) override \
	{ \

#define UNKNOWN_IMPL_ITF(iid) \
	if (riid == IID_##iid) { *object = static_cast<iid*>(this); AddRef(); return S_OK; }

#define UNKNOWN_IMPL_END \
		if (riid == IID_IUnknown) \
		{ \
			*object = static_cast<IUnknown*>(static_cast<ComBase*>(this)); \
			AddRef(); \
			return S_OK; \
		} \
		*object = {}; \
		return E_NOINTERFACE; \
	} \
	STDMETHOD_(ULONG, AddRef)() override { return ++ref_cnt; } \
	STDMETHOD_(ULONG, Release)() override { if (--ref_cnt == 0) { delete this; return 0; } else return ref_cnt; }

#define UNKNOWN_IMPL \
	UNKNOWN_IMPL_BEGIN \
	UNKNOWN_IMPL_END

template<class Itf> class ComObject
{
public:
	ComObject() = default;

	explicit ComObject(Itf* param):
		obj(param)
	{
		if (obj)
			obj->AddRef();
	}

	ComObject(const ComObject& param): obj(param.obj)
	{
		if (obj)
			obj->AddRef();
	}

	~ComObject()
	{
		Release();
	}

	void Release()
	{
		if (obj)
		{
			obj->Release();
			obj = {};
		}
	}

	operator Itf* () const
	{
		return obj;
	}

	explicit operator bool() const
	{
		return obj != nullptr;
	}

	Itf** ref()
	{
		Release();
		return &obj;
	}

	Itf* operator->() const
	{
		return obj;
	}

	Itf* operator=(Itf* param)
	{
		Release();
		obj = param;
		if (obj)
			obj->AddRef();
		return obj;
	}

	Itf* operator=(const ComObject<Itf>& param)
	{
		return *this = param.obj;
	}

	void detach(Itf** param)
	{
		*param = obj;
		obj = {};
	}

private:
	Itf* obj{};
};

class PropVariant: public PROPVARIANT
{
public:
	PropVariant()
	{
		PropVariantInit(this);
	}

	~PropVariant()
	{
		clear();
	}

	PROPVARIANT* ref()
	{
		clear();
		return this;
	}

	void detach(PROPVARIANT* var)
	{
		if (var->vt != VT_EMPTY)
			CHECK_COM(PropVariantClear(var));
		*var = *this;
		vt = VT_EMPTY;
	}

	PropVariant(const PropVariant& var)
	{
		CHECK_COM(PropVariantCopy(this, &var));
	}
	PropVariant(const PROPVARIANT& var)
	{
		CHECK_COM(PropVariantCopy(this, &var));
	}
	PropVariant(const string_view val)
	{
		vt = VT_BSTR;
		bstrVal = SysAllocStringLen(val.data(), static_cast<UINT>(val.size()));
		if (!bstrVal)
		{
			vt = VT_ERROR;
			FAIL(E_OUTOFMEMORY);
		}
	}

	PropVariant(const wchar_t* val)
	{
		vt = VT_BSTR;
		bstrVal = SysAllocStringLen(val, static_cast<UINT>(std::wcslen(val)));
		if (!bstrVal)
		{
			vt = VT_ERROR;
			FAIL(E_OUTOFMEMORY);
		}
	}

	PropVariant(bool val)
	{
		vt = VT_BOOL;
		boolVal = val? VARIANT_TRUE : VARIANT_FALSE;
	}
	PropVariant(Int32 val)
	{
		vt = VT_I4;
		lVal = val;
	}
	PropVariant(Int64 val)
	{
		vt = VT_I8;
		hVal.QuadPart = val;
	}

	PropVariant(UInt32 val)
	{
		vt = VT_UI4;
		ulVal = val;
	}

	PropVariant(UInt64 val)
	{
		vt = VT_UI8;
		uhVal.QuadPart = val;
	}

	PropVariant(const FILETIME& val)
	{
		vt = VT_FILETIME;
		filetime = val;
	}

	PropVariant& operator=(const PropVariant& var)
	{
		clear();
		CHECK_COM(PropVariantCopy(this, &var));
		return *this;
	}
	PropVariant& operator=(const PROPVARIANT& var)
	{
		clear();
		CHECK_COM(PropVariantCopy(this, &var));
		return *this;
	}
	PropVariant& operator=(const string_view val)
	{
		clear();
		vt = VT_BSTR;
		bstrVal = SysAllocStringLen(val.data(), static_cast<UINT>(val.size()));
		if (!bstrVal)
		{
			vt = VT_ERROR;
			FAIL(E_OUTOFMEMORY);
		}
		return *this;
	}

	PropVariant& operator=(const wchar_t* val)
	{
		clear();
		vt = VT_BSTR;
		bstrVal = SysAllocStringLen(val, static_cast<UINT>(std::wcslen(val)));
		if (!bstrVal)
		{
			vt = VT_ERROR;
			FAIL(E_OUTOFMEMORY);
		}
		return *this;
	}

	PropVariant& operator=(bool val)
	{
		if (vt != VT_BOOL)
		{
			clear();
			vt = VT_BOOL;
		}
		boolVal = val? VARIANT_TRUE : VARIANT_FALSE;
		return *this;
	}
	PropVariant& operator=(Int32 val)
	{
		if (vt != VT_I4)
		{
			clear();
			vt = VT_I4;
		}
		lVal = val;
		return *this;
	}
	PropVariant& operator=(Int64 val)
	{
		if (vt != VT_I8)
		{
			clear();
			vt = VT_I8;
		}
		hVal.QuadPart = val;
		return *this;
	}

	PropVariant& operator=(UInt32 val)
	{
		if (vt != VT_UI4)
		{
			clear();
			vt = VT_UI4;
		}
		ulVal = val;
		return *this;
	}

	PropVariant& operator=(UInt64 val)
	{
		if (vt != VT_UI8)
		{
			clear();
			vt = VT_UI8;
		}
		uhVal.QuadPart = val;
		return *this;
	}

	PropVariant& operator=(const FILETIME& val)
	{
		if (vt != VT_FILETIME)
		{
			clear();
			vt = VT_FILETIME;
		}
		filetime = val;
		return *this;
	}
	PropVariant& set_binary(const void* val, size_t size)
	{
		clear();
		vt = VT_BSTR;
		bstrVal = SysAllocStringByteLen(static_cast<LPCSTR>(val), static_cast<UINT>(size));
		if (bstrVal == nullptr)
		{
			vt = VT_ERROR;
			FAIL(E_OUTOFMEMORY);
		}
		return *this;
	}

	bool is_int() const
	{
		return vt == VT_I1 || vt == VT_I2 || vt == VT_I4 || vt == VT_INT || vt == VT_I8;
	}

	bool is_uint() const
	{
		return vt == VT_UI1 || vt == VT_UI2 || vt == VT_UI4 || vt == VT_UINT || vt == VT_UI8;
	}

	bool is_size() const
	{
		return vt == VT_I4 || vt == VT_INT || vt == VT_I8 || vt == VT_UI4 || vt == VT_UINT || vt == VT_UI8;
	}

	bool is_str() const
	{
		return vt == VT_BSTR || vt == VT_LPWSTR;
	}

	bool is_bool() const
	{
		return vt == VT_BOOL;
	}

	bool is_filetime() const
	{
		return vt == VT_FILETIME && (filetime.dwLowDateTime || filetime.dwHighDateTime);
	}

	Int64 get_int() const
	{
		switch (vt)
		{
		case VT_I1:
			return cVal;
		case VT_I2:
			return iVal;
		case VT_I4:
			return lVal;
		case VT_INT:
			return intVal;
		case VT_I8:
			return hVal.QuadPart;
		default:
			FAIL(E_INVALIDARG);
		}
	}

	UInt64 get_uint() const
	{
		switch (vt)
		{
		case VT_UI1:
			return bVal;
		case VT_UI2:
			return uiVal;
		case VT_UI4:
			return ulVal;
		case VT_UINT:
			return uintVal;
		case VT_UI8:
			return uhVal.QuadPart;
		default:
			FAIL(E_INVALIDARG);
		}
	}

	UInt64 get_size() const
	{
		switch (vt)
		{
		case VT_UI4:
			return ulVal;
		case VT_UINT:
			return uintVal;
		case VT_UI8:
			return uhVal.QuadPart;
		case VT_I4:
			return static_cast<UInt64>(lVal);
		case VT_INT:
			return static_cast<UInt64>(intVal);
		case VT_I8:
			return static_cast<UInt64>(hVal.QuadPart);
		default:
			FAIL(E_INVALIDARG);
		}
	}

	unsigned get_int_size() const
	{
		switch (vt)
		{
		case VT_UI1:
			return sizeof(bVal);
		case VT_UI2:
			return sizeof(uiVal);
		case VT_UI4:
			return sizeof(ulVal);
		case VT_UINT:
			return sizeof(uintVal);
		case VT_UI8:
			return sizeof(uhVal);
		case VT_I1:
			return sizeof(cVal);
		case VT_I2:
			return sizeof(iVal);
		case VT_I4:
			return sizeof(lVal);
		case VT_INT:
			return sizeof(intVal);
		case VT_I8:
			return sizeof(hVal);
		default:
			FAIL(E_INVALIDARG);
		}
	}

	string get_str() const
	{
		switch (vt)
		{
		case VT_BSTR:
			return string(bstrVal, SysStringLen(bstrVal));
		case VT_LPWSTR:
			return string(pwszVal);
		default:
			FAIL(E_INVALIDARG);
		}
	}

	bool get_bool() const
	{
		switch (vt)
		{
		case VT_BOOL:
			return boolVal == VARIANT_TRUE;
		default:
			FAIL(E_INVALIDARG);
		}
	}

	FILETIME get_filetime() const
	{
		switch (vt)
		{
		case VT_FILETIME:
			return filetime;
		default:
			FAIL(E_INVALIDARG);
		}
	}
	std::vector<unsigned char> get_binary() const
	{
		if (vt != VT_BSTR)
			FAIL(E_INVALIDARG);
		const auto data = reinterpret_cast<unsigned char*>(bstrVal);
		return std::vector<unsigned char>(data, data + SysStringByteLen(bstrVal));
	}

private:
	void clear()
	{
		if (vt != VT_EMPTY)
			CHECK_COM(PropVariantClear(this));
	}
};

class BStr
{
public:
	BStr() = default;

	BStr(BStr&&) = default;
	BStr& operator=(BStr&&) = default;

	BStr(const BStr& str)
	{
		make_copy(str);
	}

	explicit(false) BStr(const string_view str)
	{
		make_copy(str);
	}

	explicit(false) BStr(const wchar_t* str)
	{
		if (str)
			make_copy(str);
	}

	BStr& operator=(const auto& rhs)
	{
		return *this = BStr(rhs);
	}

	bool empty() const
	{
		return !bstr.get() || string_view{ *this }.empty();
	}

	explicit(false) operator string_view() const
	{
		return { bstr.get(), SysStringLen(bstr.get()) };
	}

	auto ref()
	{
		return std::out_ptr(bstr);
	}

	BSTR release()
	{
		return bstr.release();
	}

private:
	void make_copy(string_view str)
	{
		if (!SysReAllocStringLen(ref(), str.data(), static_cast<UINT>(str.size())))
			FAIL(E_OUTOFMEMORY);
	}

	struct bstr_deleter
	{
		void operator()(BSTR str) const
		{
			SysFreeString(str);
		}
	};

	std::unique_ptr<std::remove_pointer_t<BSTR>, bstr_deleter> bstr;
};
