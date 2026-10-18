#include "tone_map.h"
#include "native_common.h"
#include "bmp_output.h"
#include "bmp_codec.h"
#include "image_document.h"
#include "wic_png.h"
#include <wincodec.h>
#include <objidl.h>
#include <gdiplus.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
int failures=0,checks=0;
void Check(bool ok,const char* description) {
    ++checks; if(!ok) ++failures;
    std::printf("%s: %s\n",ok?"PASS":"FAIL",description);
}
USHORT Half(float value) {
    if(value==0) return 0;
    int exponent=0; float fraction=std::frexp(value,&exponent);
    if(exponent+14<=0) return static_cast<USHORT>(std::ldexp(value,24)+.5f);
    return static_cast<USHORT>(((exponent+14)<<10)+static_cast<unsigned>((fraction*2-1)*1024+.5f));
}
float Decode(BYTE value) {
    float v=value/255.0f;
    return v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);
}
bool DecodePng(const std::wstring& path,editor::BgraImage* image) {
    native_capture::ComPtr<IWICImagingFactory> factory;
    native_capture::ComPtr<IWICBitmapDecoder> decoder;
    native_capture::ComPtr<IWICBitmapFrameDecode> frame;
    native_capture::ComPtr<IWICFormatConverter> converter;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
        IID_IWICImagingFactory,reinterpret_cast<void**>(factory.Put()))) ||
       FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,decoder.Put())) ||
       FAILED(decoder->GetFrame(0,frame.Put())) || FAILED(frame->GetSize(&image->width,&image->height)) ||
       FAILED(factory->CreateFormatConverter(converter.Put())) ||
       FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    image->pixels.resize(static_cast<size_t>(image->width)*image->height*4);
    return SUCCEEDED(converter->CopyPixels(nullptr,image->width*4,static_cast<UINT>(image->pixels.size()),image->pixels.data()));
}
void Run(ID3D11Device* device,ID3D11DeviceContext* context,DXGI_FORMAT format,float white,const std::wstring& directory) {
    constexpr UINT width=7,height=300;
    const std::array<std::array<BYTE,3>,7> colors={{{255,255,255},{77,77,77},{128,128,128},
        {192,192,192},{224,224,224},{64,128,224},{220,200,180}}};
    UINT pixelBytes=format==DXGI_FORMAT_R16G16B16A16_FLOAT?8:4;
    UINT pitch=width*pixelBytes+24; // Deliberately padded source rows.
    std::vector<BYTE> input(static_cast<size_t>(pitch)*height,0xcc),expected(width*height*4);
    for(UINT y=0;y<height;++y) for(UINT x=0;x<width;++x) {
        auto c=colors[(x+y)%colors.size()];
        BYTE* pixel=input.data()+y*pitch+x*pixelBytes;
        BYTE* want=expected.data()+(y*width+x)*4;
        if(pixelBytes==8) {
            USHORT values[]={Half(Decode(c[0])*white),Half(Decode(c[1])*white),Half(Decode(c[2])*white),Half(.25f)};
            std::memcpy(pixel,values,8);
            for(int ch=0;ch<3;++ch) want[2-ch]=static_cast<BYTE>(c[ch]*.9063317533f+.5f);
        } else {
            pixel[0]=c[2]; pixel[1]=c[1]; pixel[2]=c[0]; pixel[3]=static_cast<BYTE>((x+y)%256);
            std::memcpy(want,pixel,3);
        }
        want[3]=255;
    }
    D3D11_TEXTURE2D_DESC desc{}; desc.Width=width; desc.Height=height;
    desc.MipLevels=desc.ArraySize=1; desc.SampleDesc.Count=1; desc.Format=format;
    D3D11_SUBRESOURCE_DATA initial{}; initial.pSysMem=input.data(); initial.SysMemPitch=pitch;
    native_capture::ComPtr<ID3D11Texture2D> texture;
    Check(SUCCEEDED(device->CreateTexture2D(&desc,&initial,texture.Put())),"create anonymous WARP texture with padded rows");
    if(!texture) return;
    auto output=native_capture::ReadbackAndToneMap(device,context,texture.Get(),white,false);
    bool valid=output.width==width && output.height==height && output.sourceFormat==static_cast<UINT>(format) && output.bgra.size()==expected.size();
    Check(valid,"production readback preserves geometry/format across worker rows");
    if(!valid) return;
    bool colorsMatch=true;
    for(size_t i=0;i<expected.size();++i) colorsMatch=colorsMatch && std::abs(int(output.bgra[i])-int(expected[i]))<=(pixelBytes==8 && i%4!=3?1:0);
    Check(colorsMatch,"mapped channel order, encoded colors and opaque output alpha match policy");
    if(pixelBytes==8) {
        const BYTE anchors[]={231,70,116,174,203}; bool anchorsMatch=true;
        for(UINT i=0;i<5;++i) anchorsMatch=anchorsMatch && output.bgra[i*4]==anchors[i];
        std::printf("SDR_ANCHORS white=%.1f white=%u 77=%u 128=%u 192=%u 224=%u\n",white,
            output.bgra[0],output.bgra[4],output.bgra[8],output.bgra[12],output.bgra[16]);
        Check(anchorsMatch,"white231 and 77->70/128->116/192->174/224->203 remain exact");
    }
    auto crop=native_capture::ReadbackAndToneMap(device,context,texture.Get(),white,false,{true,-2,2,6,4});
    bool cropMatch=crop.width==4 && crop.height==4 && crop.bgra.size()==64;
    if(cropMatch) for(UINT y=0;y<4;++y) for(UINT x=0;x<4;++x) for(UINT ch=0;ch<4;++ch)
        cropMatch=cropMatch && crop.bgra[(y*4+x)*4+ch]==output.bgra[((y+2)*width+x)*4+ch];
    Check(cropMatch,"actual D3D clamped region readback preserves selected pixel coordinates");
    auto invalid=native_capture::ReadbackAndToneMap(device,context,texture.Get(),white,false,{true,20,0,2,2});
    Check(invalid.bgra.empty() && !invalid.width && !invalid.height,"out-of-frame readback is rejected without pixels");
    auto base=directory+L"\\anonymous-"+std::to_wstring(static_cast<UINT>(format))+L"-"+std::to_wstring(static_cast<int>(white*10));
    std::wstring error; editor::BgraImage loaded;
    Check(native_capture::SaveTopDownBmp(base+L".bmp",output.width,output.height,output.bgra) &&
        editor::LoadBmp(base+L".bmp",&loaded,&error) && loaded.pixels==output.bgra,"production capture BMP writer and editor decoder preserve mapped BGRA");
    if(!loaded.IsValid()) return;
    editor::ImageDocument document(std::move(loaded));
    auto balanced=document.Render();
    Check(document.GetImageTone()==editor::ImageTone::Balanced && balanced.pixels==output.bgra,"default Balanced ImageDocument does not retone mapped RGB");
    editor::BgraImage decodedPng;
    Check(editor::SavePng(base+L".png",balanced,&error) && DecodePng(base+L".png",&decodedPng) &&
        decodedPng.width==output.width && decodedPng.height==output.height && decodedPng.pixels==output.bgra,
        "production BMP -> Balanced document -> PNG preserves exact mapped image pixels");
}
}
int main(int argc,char** argv) {
    if(argc!=2 || FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 2;
    Gdiplus::GdiplusStartupInput startup; ULONG_PTR token=0;
    if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok) return 2;
    {
        native_capture::ComPtr<ID3D11Device> device; native_capture::ComPtr<ID3D11DeviceContext> context;
        if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.Put(),nullptr,context.Put()))) return 2;
        std::wstring directory(argv[1],argv[1]+std::strlen(argv[1]));
        for(float white:{1.0f,2.5f,3.5f,6.0f}) for(auto format:{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_B8G8R8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB})
            Run(device.Get(),context.Get(),format,white,directory);
    }
    Gdiplus::GdiplusShutdown(token); CoUninitialize();
    std::printf("RENDERING_INTEGRATION checks=%d failures=%d\n",checks,failures);
    return failures?1:0;
}
