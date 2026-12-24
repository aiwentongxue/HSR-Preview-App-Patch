// Drive the Windows H.264 decoder MFT directly, one Annex-B access unit per input.
// The silent test pattern must contain one AUD per access unit, e.g. x264 aud=1.
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mftransform.h>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include <cstring>

static void check(HRESULT hr, const char *call, int line) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "line %d %s: %08lx\n", line, call, static_cast<unsigned long>(hr));
        std::exit(2);
    }
}
#define OK(call) check((call), #call, __LINE__)
static const GUID h264Decoder = {0x62ce7e72,0x4c71,0x4d20,{0xb1,0x5d,0x45,0x28,0x31,0xa8,0x7d,0x9d}};
static IMFTransform *decoder;
static UINT32 width, height;
static GUID format;
static unsigned inputs, outputs, changes, first, previous;
static MFT_OUTPUT_STREAM_INFO info;

static void outputType() {
    for (DWORD i=0;;++i) {
        IMFMediaType *type=nullptr;
        OK(decoder->GetOutputAvailableType(0,i,&type));
        GUID subtype;
        OK(type->GetGUID(MF_MT_SUBTYPE,&subtype));
        if (subtype == format) {
            OK(decoder->SetOutputType(0,type,0));
            type->Release();
            OK(decoder->GetOutputStreamInfo(0,&info));
            return;
        }
        type->Release();
    }
}
static IMFSample *createSample(DWORD bytes,const BYTE *input=nullptr) {
    IMFSample *sample=nullptr;
    IMFMediaBuffer *buf=nullptr;
    OK(MFCreateSample(&sample));
    OK(MFCreateMemoryBuffer(bytes,&buf));
    if (input) {
        BYTE *data=nullptr;
        OK(buf->Lock(&data,nullptr,nullptr));
        std::memcpy(data,input,bytes);
        OK(buf->Unlock());
        OK(buf->SetCurrentLength(bytes));
        OK(sample->SetSampleTime(inputs*10000000LL/30));
        OK(sample->SetSampleDuration(10000000LL/30));
    }
    OK(sample->AddBuffer(buf));
    buf->Release();
    return sample;
}
static void receive() {
    for (int n=0; n<128; ++n) {
        DWORD flags=0;
        MFT_OUTPUT_DATA_BUFFER out={};
        if (!(info.dwFlags & MFT_OUTPUT_STREAM_PROVIDES_SAMPLES)) out.pSample=createSample(info.cbSize);
        HRESULT hr=decoder->ProcessOutput(0,1,&out,&flags);
        if (out.pEvents) out.pEvents->Release();
        if (FAILED(hr)) {
            if (out.pSample) out.pSample->Release();
            if (hr==MF_E_TRANSFORM_NEED_MORE_INPUT) return;
            if (hr==MF_E_TRANSFORM_STREAM_CHANGE) { outputType(); continue; }
            OK(hr);
        }
        if (!out.pSample) std::exit(3);
        IMFMediaBuffer *buf=nullptr;
        OK(out.pSample->ConvertToContiguousBuffer(&buf));
        DWORD size=0;
        BYTE *data=nullptr;
        OK(buf->Lock(&data,nullptr,&size));
        if (size!=width*height*(format==MFVideoFormat_NV12?3u:4u)/2u) {
            std::fprintf(stderr,"bad frame size %lu\n",size); std::exit(4);
        }
        uint32_t hash=2166136261u;
        for (DWORD i=0;i<size;i+=509) hash=(hash^data[i])*16777619u;
        if (outputs && previous!=hash) ++changes;
        previous=hash;
        if (!outputs++) {
            first=inputs;
            std::printf("first_frame_after=%u inputs size=%lu\n",inputs,size);
            std::fflush(stdout);
        }
        OK(buf->Unlock());
        buf->Release();
        out.pSample->Release();
    }
    std::exit(5);
}
int wmain(int argc,wchar_t **argv) {
    if(argc!=6) return 64;
    width=_wtoi(argv[2]); height=_wtoi(argv[3]); unsigned expected=_wtoi(argv[4]);
    format=!wcscmp(argv[5],L"YUY2")?MFVideoFormat_YUY2:MFVideoFormat_NV12;
    FILE *f=_wfopen(argv[1],L"rb");
    if (!f) return 6;
    std::fseek(f,0,SEEK_END);
    long size=std::ftell(f); std::rewind(f);
    if (size<5 || size>200000000) return 7;
    std::vector<BYTE> stream(size);
    if (std::fread(stream.data(),1,stream.size(),f)!=stream.size()) return 8;
    std::fclose(f);
    std::vector<size_t> offsets;
    for(size_t i=0;i+4<=stream.size();++i)
        if (!std::memcmp(stream.data()+i,"\0\0\1\x09",4)) offsets.push_back(i && !stream[i-1] ? i-1 : i);
    if(offsets.size()!=expected) {std::fprintf(stderr,"AUD count %zu\n",offsets.size());return 9;}
    offsets[0]=0;
    offsets.push_back(stream.size());
    OK(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    OK(MFStartup(MF_VERSION));
    OK(CoCreateInstance(h264Decoder,nullptr,CLSCTX_INPROC_SERVER,IID_IMFTransform,(void**)&decoder));
    IMFMediaType *in=nullptr;
    OK(MFCreateMediaType(&in));
    OK(in->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));
    OK(in->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_H264));
    OK(MFSetAttributeSize(in,MF_MT_FRAME_SIZE,width,height));
    OK(MFSetAttributeRatio(in,MF_MT_FRAME_RATE,30,1));
    OK(in->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
    OK(decoder->SetInputType(0,in,0));
    in->Release();
    outputType();
    OK(decoder->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0));
    OK(decoder->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0));
    ULONGLONG start=GetTickCount64();
    for(unsigned i=0;i<expected;++i) {
        IMFSample *sample=createSample(DWORD(offsets[i+1]-offsets[i]),stream.data()+offsets[i]);
        OK(decoder->ProcessInput(0,sample,0));
        sample->Release();
        ++inputs;
        receive();
    }
    OK(decoder->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM,0));
    OK(decoder->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN,0));
    receive();
    decoder->Release();
    OK(MFShutdown());
    CoUninitialize();
    std::printf("MFT inputs=%u outputs=%u changes=%u first=%u elapsed=%llums\n",
                inputs,outputs,changes,first,GetTickCount64()-start);
    return outputs==expected && changes+1==outputs ? 0:10;
}
