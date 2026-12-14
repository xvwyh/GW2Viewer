export module GW2Viewer.Common.FourCC;
import GW2Viewer.Common;

namespace GW2Viewer
{

consteval uint32 makefcc(char const (&magic)[4])
{
    return magic[0] << 0 | magic[1] << 8 | magic[2] << 16;
}
consteval uint32 makefcc(char const (&magic)[5])
{
    return magic[0] << 0 | magic[1] << 8 | magic[2] << 16 | magic[3] << 24;
}

#define FourCC(magic) magic = makefcc(#magic)
export enum class fcc : uint32
{
    Empty = 0,

    PF = makefcc("PF  "),

    FourCC(ATEX),
    FourCC(ATTX),
    FourCC(ATEC),
    FourCC(ATEP),
    FourCC(ATEU),
    FourCC(ATET),
    _3DCX = makefcc("3DCX"),
    DXT = makefcc("DXT "),
    DDS = makefcc("DDS "),
    FourCC(strs),
    FourCC(asnd),
    FourCC(RIFF),
    TTF = 0x00000100,
    FourCC(wOFF),
    FourCC(OggS),
    FourCC(ARAP),
    FourCC(CTEX),
    FourCC(CTEU),

    // Texture codec
    FourCC(DXT1),
    FourCC(DXT2),
    FourCC(DXT3),
    FourCC(DXT4),
    FourCC(DXT5),
    FourCC(DXTN),
    FourCC(DXTL),
    FourCC(DXTA),
    FourCC(R32F),

    // RIFF FourCC
    FourCC(WEBP),

    // PF FourCC
    FourCC(ARMF),
    FourCC(ASND),
    FourCC(ABNK),
    FourCC(ABIX),
    FourCC(AMSP),
    FourCC(CDHS),
    FourCC(CINP),
    FourCC(cntc),
    FourCC(GR2S),
    FourCC(MODL),
    FourCC(ANIM),
    FourCC(COLL),
    FourCC(PRPS),
    FourCC(SKEL),
    FourCC(TOOL),
    FourCC(GEOM),
    FourCC(EXPA),
    FourCC(DEPS),
    FourCC(eula),
    FourCC(hvkC),
    FourCC(locl),
    FourCC(mapc),
    FourCC(mpsd),
    FourCC(PIMG),
    FourCC(PGTB),
    FourCC(AMAT),
    FourCC(anic),
    FourCC(emoc),
    FourCC(prlt),
    FourCC(cmpc),
    FourCC(txtm),
    FourCC(txtV),
    FourCC(txtv),
    PNG = 0x474e5089,
    FourCC(cmaC),
    FourCC(mMet),
    FourCC(AFNT),
    FourCC(bone),
    FourCC(STAR),

    // PF Chunk FourCC
    FourCC(FOOT),
    FourCC(BKCK),
    FourCC(Main),
    FourCC(vari),
    FourCC(BIDX),
    FourCC(MFST),
    FourCC(mfst),
    FourCC(comp),
};
#undef FourCC

}
