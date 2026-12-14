export module GW2Viewer.Data.Composite.Manager;
import GW2Viewer.Common;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Composite.Composite;
import GW2Viewer.Data.Composite.Types;
import GW2Viewer.Data.Pack.PackFile;
import GW2Viewer.Utils.Async.ProgressBarContext;
import std;
import magic_enum;

export namespace GW2Viewer::Data::Composite
{

struct Manager
{
    bool IsLoaded() const { return m_loaded; }
    void Load(Utils::Async::ProgressBarContext& progress);

    auto const& GetBlitRects() const { return m_blitRects; }
    auto const& GetBoneScales() const { return m_boneScales; }
    BoneScale const& GetBoneScale(uint32 index) const { return GetBoneScales().at(index); }
    auto const& GetRaceSexData() const { return m_raceSexDataByRaceToken; }
    RaceData const& GetRaceSexData(Token64 raceToken) const { return *GetRaceSexData().at(raceToken); }
    RaceData const& GetRaceSexData(Race race, Sex sex) const { return *m_raceSexDataByRaceSex[race][sex]; }

    uint32 GetItemColorChannelMaterialType(Token64 raceToken, Token64 compositeToken, uint32 channel) const;

private:
    bool m_loaded = false;
    std::unique_ptr<Pack::PackFile> m_file;
    std::vector<BlitRectSet> m_blitRects;
    std::vector<BoneScale> m_boneScales;
    std::vector<RaceData> m_raceSexData;
    std::unordered_map<Token64, RaceData const*> m_raceSexDataByRaceToken;
    magic_enum::containers::array<Race, magic_enum::containers::array<Sex, RaceData const*>> m_raceSexDataByRaceSex;
};

}
