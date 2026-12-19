#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <mmdeviceapi.h>
#include <wrl.h>

using namespace Microsoft::WRL;
namespace {
class Activation final : public RuntimeClass<RuntimeClassFlags<ClassicCom>,
                                              IActivateAudioInterfaceCompletionHandler, FtmBase> {
public:
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~Activation() { if (done) CloseHandle(done); }
    HRESULT STDMETHODCALLTYPE ActivateCompleted(IActivateAudioInterfaceAsyncOperation *) override {
        SetEvent(done);
        return S_OK;
    }
};
}

// Fail closed. Capturing the default render endpoint would also send unrelated apps.
extern "C" __declspec(dllexport) HRESULT bk_audio(DWORD pid, IAudioClient **out) {
    if (!pid || !out) return E_INVALIDARG;
    *out = nullptr;
    AUDIOCLIENT_ACTIVATION_PARAMS params{};
    params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
    params.ProcessLoopbackParams.TargetProcessId = pid;
    params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT variant{};
    variant.vt = VT_BLOB;
    variant.blob.cbSize = sizeof(params);
    variant.blob.pBlobData = reinterpret_cast<BYTE *>(&params);
    auto callback = Make<Activation>();
    if (!callback || !callback->done) return E_OUTOFMEMORY;
    ComPtr<IActivateAudioInterfaceAsyncOperation> op;
    HRESULT hr = ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient),
                                             &variant, callback.Get(), &op);
    if (FAILED(hr)) return hr;
    if (WaitForSingleObject(callback->done, 5000) != WAIT_OBJECT_0) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    ComPtr<IUnknown> result;
    HRESULT status = E_FAIL;
    hr = op->GetActivateResult(&status, &result);
    if (FAILED(hr)) return hr;
    if (FAILED(status)) return status;
    return result ? result.CopyTo(out) : E_FAIL;
}
