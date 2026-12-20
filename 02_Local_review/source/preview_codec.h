#pragma once
// Windows Imaging Component: no third-party runtime or extra DLL needed.
#include <cstdint>
#include <filesystem>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <wincodec.h>
#include <ocidl.h>
#endif
namespace PreviewCodec {
#ifdef _WIN32
template<class T> struct ComPtr {
    T* p=nullptr;
    ComPtr()=default; ComPtr(const ComPtr&)=delete; ComPtr& operator=(const ComPtr&)=delete;
    ~ComPtr(){if(p)p->Release();}
    T* operator->()const{return p;}
    T** put(){return &p;}
};
struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    bool ok()const{return SUCCEEDED(result)||result==RPC_E_CHANGED_MODE;}
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
};
inline bool loadJpeg(const std::filesystem::path& path,uint32_t* rgba,uint32_t w,uint32_t h){
    if(!std::filesystem::is_regular_file(path))return false;
    Apartment apartment;if(!apartment.ok())return false;
    ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,reinterpret_cast<void**>(factory.put()))))return false;
    if(FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.put()))||FAILED(decoder->GetFrame(0,frame.put())))return false;
    UINT width=0,height=0;
    if(FAILED(frame->GetSize(&width,&height))||width!=w||height!=h)return false;
    if(FAILED(factory->CreateFormatConverter(converter.put()))||FAILED(converter->Initialize(frame.p,GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0.,WICBitmapPaletteTypeCustom)))return false;
    return SUCCEEDED(converter->CopyPixels(nullptr,w*4,w*h*4,reinterpret_cast<BYTE*>(rgba)));
}
inline bool saveJpeg(const std::filesystem::path& path,const uint32_t* rgba,uint32_t w,uint32_t h){
    Apartment apartment;if(!apartment.ok())return false;
    ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;ComPtr<IPropertyBag2> properties;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,reinterpret_cast<void**>(factory.put()))))return false;
    if(FAILED(factory->CreateStream(stream.put()))||FAILED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE))||FAILED(factory->CreateEncoder(GUID_ContainerFormatJpeg,nullptr,encoder.put()))||FAILED(encoder->Initialize(stream.p,WICBitmapEncoderNoCache))||FAILED(encoder->CreateNewFrame(frame.put(),properties.put())))return false;
    PROPBAG2 option{};option.pstrName=const_cast<LPOLESTR>(L"ImageQuality");
    VARIANT value{};value.vt=VT_R4;value.fltVal=0.90f;
    if(!properties.p||FAILED(properties->Write(1,&option,&value)))return false;
    if(FAILED(frame->Initialize(properties.p))||FAILED(frame->SetSize(w,h)))return false;
    WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    if(FAILED(frame->SetPixelFormat(&format))||!IsEqualGUID(format,GUID_WICPixelFormat24bppBGR))return false;
    std::vector<BYTE> bgr(size_t(w)*h*3);
    for(size_t i=0;i<size_t(w)*h;++i){const uint32_t p=rgba[i];bgr[3*i]=BYTE(p>>16);bgr[3*i+1]=BYTE(p>>8);bgr[3*i+2]=BYTE(p);}
    return SUCCEEDED(frame->WritePixels(h,w*3,static_cast<UINT>(bgr.size()),bgr.data()))&&SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit());
}
#else
inline bool loadJpeg(const std::filesystem::path&,uint32_t*,uint32_t,uint32_t){return false;}
inline bool saveJpeg(const std::filesystem::path&,const uint32_t*,uint32_t,uint32_t){return false;}
#endif
}
