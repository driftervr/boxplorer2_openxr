#pragma once
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdint>
#include <stdexcept>
#include <algorithm>
namespace Tga {
struct Level {uint32_t w,h;size_t offset;};
struct Image {std::vector<uint8_t> rgba;std::vector<Level> levels;};
inline Image read(const std::filesystem::path& path){
 std::ifstream in(path,std::ios::binary);uint8_t h[18]{};if(!in.read(reinterpret_cast<char*>(h),18))throw std::runtime_error("Invalid TGA header");
 uint32_t w=h[12]+256u*h[13],height=h[14]+256u*h[15],channels=h[16]/8;
 if(h[1]||h[2]!=2||(h[16]!=24&&h[16]!=32)||!w||!height||w>8192||height>8192||(h[17]&0xc0))throw std::runtime_error("Only uncompressed true-color TGA supported");
 in.seekg(h[0],std::ios::cur);std::vector<uint8_t> raw(size_t(w)*height*channels);if(!in.read(reinterpret_cast<char*>(raw.data()),raw.size()))throw std::runtime_error("Truncated TGA pixels");
 Image image;image.levels.push_back({w,height,0});image.rgba.resize(size_t(w)*height*4);
 // Match OpenGL texture coordinates: v=0 corresponds to the original bottom row.
 for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<w;++x){auto from=(size_t((h[17]&32)?height-1-y:y)*w+((h[17]&16)?w-1-x:x))*channels;auto to=(size_t(y)*w+x)*4;image.rgba[to]=raw[from+2];image.rgba[to+1]=raw[from+1];image.rgba[to+2]=raw[from];image.rgba[to+3]=channels==4?raw[from+3]:255;}
 // CPU box-filtered mip chain, independent of GPU linear-blit capabilities.
 while(w>1||height>1){auto old=image.levels.back();uint32_t nw=std::max(1u,w/2),nh=std::max(1u,height/2);size_t start=image.rgba.size();image.levels.push_back({nw,nh,start});image.rgba.resize(start+size_t(nw)*nh*4);for(uint32_t y=0;y<nh;++y)for(uint32_t x=0;x<nw;++x)for(unsigned c=0;c<4;++c){unsigned sum=0,count=0;for(uint32_t sy=y*height/nh;sy<(y+1)*height/nh;++sy)for(uint32_t sx=x*w/nw;sx<(x+1)*w/nw;++sx){sum+=image.rgba[old.offset+(size_t(sy)*w+sx)*4+c];++count;}image.rgba[start+(size_t(y)*nw+x)*4+c]=uint8_t((sum+count/2)/count);}w=nw;height=nh;}
 return image;
}
}
