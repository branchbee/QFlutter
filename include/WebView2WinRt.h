#pragma once

// Minimal WinRT ABI declarations used by the WebView2 offscreen capture
// pipeline (src/plugins/WebViewTexture.cpp).
//
// The MinGW toolchain ships only C-style WinRT headers and lacks C++/WinRT,
// so the handful of WinRT interfaces we need (Windows.UI.Composition visuals,
// Windows.Graphics.Capture frame pool / item, Direct3D11 interop) are declared
// here with the exact vtable layouts and IIDs from the Windows SDK.
// Windows-only: include from Windows translation units only.

#if !defined(_WIN32)
#error "WebView2WinRt.h is Windows-only"
#endif

#include <windows.h>
#include <inspectable.h>
#include <winstring.h>

namespace qfrt {

typedef unsigned char wbool;

struct Vector2 {
    FLOAT X, Y;
};
struct Vector3 {
    FLOAT X, Y, Z;
};
struct SizeInt32 {
    INT32 Width, Height;
};
struct EventToken {
    INT64 Value;
};

inline const GUID kIID_IActivationFactory = {
    0x00000035, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

MIDL_INTERFACE("00000035-0000-0000-c000-000000000046")
IActivationFactory : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE ActivateInstance(IInspectable** instance) = 0;
};

MIDL_INTERFACE("02f6bc74-ed20-4773-afe6-d49b4a93db32")
IContainerVisual : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_Children(void** value) = 0;
};

MIDL_INTERFACE("8b745505-fd3e-4a98-84a8-e949468c6bcb")
IVisualCollection : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_Count(INT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAbove(void* newChild, void* sibling) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAtBottom(void* newChild) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAtTop(void* newChild) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertBelow(void* newChild, void* sibling) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(void* child) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveAll() = 0;
};

// Windows.UI.Composition.Visual — full vtable up to put_TransformMatrix so the
// indices of put_IsVisible/put_Size match the SDK.
MIDL_INTERFACE("117e202d-a859-4c89-873b-c2aa566788e3")
IVisual : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_AnchorPoint(Vector2* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AnchorPoint(Vector2 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackfaceVisibility(int* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BackfaceVisibility(int v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderMode(int* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderMode(int v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CenterPoint(Vector3* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CenterPoint(Vector3 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Clip(void** v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Clip(void* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CompositeMode(int* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_CompositeMode(int v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(wbool* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(wbool v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Offset(Vector3* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Offset(Vector3 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Opacity(FLOAT* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Opacity(FLOAT v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Orientation(void* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Orientation(void* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Parent(void** v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngle(FLOAT* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngle(FLOAT v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAngleInDegrees(FLOAT* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAngleInDegrees(FLOAT v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RotationAxis(Vector3* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RotationAxis(Vector3 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Scale(Vector3* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Scale(Vector3 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(Vector2* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Size(Vector2 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TransformMatrix(void* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_TransformMatrix(void* v) = 0;
};

MIDL_INTERFACE("3052b611-56c3-4c3e-8bf3-f6e1ad473f06")
IVisual2 : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_ParentForTransform(void** v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ParentForTransform(void* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RelativeOffsetAdjustment(Vector3* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RelativeOffsetAdjustment(Vector3 v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_RelativeSizeAdjustment(Vector2* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_RelativeSizeAdjustment(Vector2 v) = 0;
};

// Windows.UI.Composition.Compositor — only the leading slots needed for
// CreateContainerVisual (index 3 after the three IInspectable methods).
MIDL_INTERFACE("b403ca50-7f8c-4e83-985f-cc45060036d8")
ICompositor : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE _slot0(void* a) = 0;
    virtual HRESULT STDMETHODCALLTYPE _slot1(void* a) = 0;
    virtual HRESULT STDMETHODCALLTYPE _slot2(void* a, void* b) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateContainerVisual(IContainerVisual** result) = 0;
};

// Opaque WinRT objects: we only pass them around and QueryInterface through
// their raw IUnknown layout.
MIDL_INTERFACE("e2fdc0e0-0b7f-5c1a-9a38-1b1f8e5f7a01")
IDirect3DDevice : public IInspectable {
public:
};

MIDL_INTERFACE("a21c1a1c-7a1e-5a29-8c28-0d4d2f0e6a02")
IDirect3DSurface : public IInspectable {
public:
};

MIDL_INTERFACE("79c3f95b-31f7-4ec2-a464-632ef5d30760")
IGraphicsCaptureItem : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_DisplayName(HSTRING* v) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(SizeInt32* v) = 0;
};

MIDL_INTERFACE("a87ebea5-457c-5788-ab47-0cf1d3637e74")
IGraphicsCaptureItemStatics : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE CreateFromVisual(IVisual* visual,
                                                       IGraphicsCaptureItem** result) = 0;
};

MIDL_INTERFACE("fa50c623-38da-4b32-acf3-fa9734ad800e")
IDirect3D11CaptureFrame : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE get_Surface(IDirect3DSurface** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_SystemRelativeTime(INT64* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ContentSize(SizeInt32* value) = 0;
};

MIDL_INTERFACE("814e42a9-f70f-4ad7-939b-fddcc6eb880d")
IGraphicsCaptureSession : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE StartCapture() = 0;
};

MIDL_INTERFACE("24eb6d22-1975-422e-82e7-780dbd8ddf24")
IDirect3D11CaptureFramePool : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE Recreate(IDirect3DDevice* device, int pixelFormat,
                                               INT32 numberOfBuffers, SizeInt32 size) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetNextFrame(IDirect3D11CaptureFrame** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameArrived(void* handler,
                                                       EventToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameArrived(EventToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateCaptureSession(
        IGraphicsCaptureItem* item, IGraphicsCaptureSession** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_DispatcherQueue(void** value) = 0;
};

MIDL_INTERFACE("7784056a-67aa-4d53-ae54-1088d5a8ca21")
IDirect3D11CaptureFramePoolStatics : public IInspectable {
public:
    virtual HRESULT STDMETHODCALLTYPE Create(IDirect3DDevice* device, int pixelFormat,
                                             INT32 numberOfBuffers, SizeInt32 size,
                                             IDirect3D11CaptureFramePool** result) = 0;
};

// ABI interop used to unwrap a WinRT IDirect3DSurface into its backing
// ID3D11Texture2D.
MIDL_INTERFACE("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1")
IDirect3DDxgiInterfaceAccess : public IUnknown {
public:
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void** object) = 0;
};

}  // namespace qfrt
