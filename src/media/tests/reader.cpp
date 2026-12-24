// Offline Windows Media Foundation integration test. Supply a silent H.264 MP4.
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

static void check(HRESULT hr, const char *what, int line) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "line %d %s: %08lx\n", line, what, static_cast<unsigned long>(hr));
        std::exit(2);
    }
}
#define OK(call) check((call), #call, __LINE__)

int wmain(int argc, wchar_t **argv) {
    if (argc != 6) return 64;
    const unsigned width = _wtoi(argv[2]), height = _wtoi(argv[3]), expected = _wtoi(argv[4]);
    bool yuy = !wcscmp(argv[5], L"YUY2");
    OK(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    OK(MFStartup(MF_VERSION));
    IMFSourceReader *reader = nullptr;
    OK(MFCreateSourceReaderFromURL(argv[1], nullptr, &reader));
    const DWORD video = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    IMFMediaType *out = nullptr;
    OK(MFCreateMediaType(&out));
    OK(out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video));
    OK(out->SetGUID(MF_MT_SUBTYPE, yuy ? MFVideoFormat_YUY2 : MFVideoFormat_NV12));
    OK(reader->SetCurrentMediaType(video, nullptr, out));
    out->Release();
    unsigned count = 0, changes = 0;
    uint32_t last = 0;
    bool eos = false;
    LONGLONG start = GetTickCount64();
    for (unsigned tick = 0; tick < expected * 2 + 32; ++tick) {
        DWORD flags = 0, stream = 0;
        LONGLONG ts = 0;
        IMFSample *sample = nullptr;
        OK(reader->ReadSample(video, 0, &stream, &flags, &ts, &sample));
        if (flags & MF_SOURCE_READERF_ERROR) return 3;
        if (sample) {
            IMFMediaBuffer *buf = nullptr;
            OK(sample->ConvertToContiguousBuffer(&buf));
            BYTE *bytes = nullptr;
            DWORD length = 0;
            OK(buf->Lock(&bytes, nullptr, &length));
            if (length != width * height * (yuy ? 4u : 3u) / 2u) {
                std::fprintf(stderr, "unexpected frame size %lu\n", length);
                return 4;
            }
            uint32_t hash = 2166136261u;
            for (DWORD i=0; i<length; i+=509) hash = (hash ^ bytes[i]) * 16777619u;
            if (count && last != hash) ++changes;
            last = hash;
            ++count;
            if (count==1) {std::printf("first_frame=%llums bytes=%lu\n", GetTickCount64()-start,length); std::fflush(stdout);}
            OK(buf->Unlock());
            buf->Release();
            sample->Release();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) { eos=true; break; }
    }
    reader->Release();
    OK(MFShutdown());
    CoUninitialize();
    std::printf("video=%ux%u format=%s frames=%u changes=%u eos=%d elapsed=%llums\n",
                width, height, yuy ? "YUY2" : "NV12", count, changes, eos, GetTickCount64()-start);
    return eos && count == expected && changes + 1 == expected ? 0 : 5;
}
