module GW2Viewer.Data.Composite.Manager;
import GW2Viewer.Common.FourCC;
import GW2Viewer.Data.Game;

namespace GW2Viewer::Data::Composite
{

void Manager::Load(Utils::Async::ProgressBarContext& progress)
{
    if (m_loaded)
        return;

    if ((m_file = G::Game.Archive.GetPackFile(154681)))
    {
        auto const& chunk = m_file->QueryChunk(fcc::comp);

        m_blitRects.reserve(chunk["blitRects[]"].GetArraySize());
        for (auto const blitRect : chunk["blitRects"])
        {
            auto& set = m_blitRects.emplace_back(blitRect["name"], blitRect["size"]);
            set.Rects.reserve(blitRect["rectArray[]"].GetArraySize());
            for (std::array<int, 4> const rect : blitRect["rectArray"])
                set.Rects.emplace_back(ImVec2i { rect[0], rect[1] }, ImVec2i { rect[2], rect[3] });
            for (byte const index : blitRect["rectIndex"])
                set.RectIndex.emplace_back(index);
        }

        m_boneScales.reserve(chunk["boneScales[]"].GetArraySize());
        for (auto const boneScale : chunk["boneScales"])
            m_boneScales.emplace_back(boneScale);

        m_raceSexData.reserve(chunk["raceSexData[]"].GetArraySize());
        for (auto const raceSexData : chunk["raceSexData"])
        {
            auto& data = m_raceSexData.emplace_back(raceSexData);
            m_raceSexDataByRaceToken.try_emplace(raceSexData["nameToken"], &data);
            for (auto const race : magic_enum::enum_values<Race>())
                for (auto const sex : magic_enum::enum_values<Sex>())
                    if (Token64(std::format("{}{}", race, sex)) == raceSexData["nameToken"])
                        m_raceSexDataByRaceSex[race][sex] = &data;

            data.BoneScales.reserve(raceSexData["bodyBoneScales[]"].GetArraySize());
            for (auto const [boneScale, file] : std::views::zip(raceSexData["bodyBoneScales"], raceSexData["bodyBoneScaleFiles"]))
                data.BoneScales.emplace_back(boneScale).Name = (std::wstring_view)file;

            for (auto const fileData : raceSexData["fileData"])
                data.FileData.try_emplace((Token64)fileData["name"], fileData); // TODO: How to deal with duplicates? Keep first or overwrite with last?

            for (auto const variant : raceSexData["variants"])
                data.Variants.try_emplace((Token64)variant["token"], variant);  // TODO: How to deal with duplicates? Keep first or overwrite with last?

            for (auto const animOverride : raceSexData["animOverrides"])
                if (!data.AnimationOverrides.try_emplace((Token64)animOverride["animRole"], animOverride["filepath"]).second)
                    std::terminate();
        }
    }

    m_loaded = true;
}

uint32 Manager::GetItemColorChannelMaterialType(Token64 raceToken, Token64 compositeToken, uint32 channel) const
{
    auto const fileData = GetRaceSexData(raceToken).GetFileData(compositeToken);
    return fileData ? fileData->GetColorChannelMaterialType(channel) : 0;
}

}
