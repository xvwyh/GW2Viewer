module GW2Viewer.Data.Composite.Types;
import GW2Viewer.Data.Game;

namespace GW2Viewer::Data::Composite
{

Color::Color(Pack::Layout::Traversal::FieldIterator const& fields)
{
    Brightness = (byte)fields["brightness"] / 128.0f - 1.0f;
    Contrast   = (byte)fields["contrast"]   / 128.0f;
    Hue        = (byte)fields["hue"]        / 256.0f * 2 * 3.1415927f;
    Saturation = (byte)fields["saturation"] / 128.0f;
    Lightness  = (byte)fields["lightness"]  / 128.0f;
    UpdateColorShiftMatrix();
}
Color::Color(Content::ContentObject const& colorDef, uint32 materialType)
{
    for (auto const& [index, type] : colorDef["Material->Type"] | std::views::enumerate)
    {
        if (!(uint32)type || (uint32)type == materialType)
        {
            Brightness = ((float)colorDef["Material->Brightness"][index] - 128.0f) / 128.0f;
            Contrast   =  (float)colorDef["Material->Contrast"  ][index] / 128.0f;
            Hue        =  (float)colorDef["Material->Hue"       ][index] * 3.1415927f / 180.0f;
            Saturation =  (float)colorDef["Material->Saturation"][index] / 128.0f;
            Lightness  =  (float)colorDef["Material->Lightness" ][index] / 128.0f;
            if ((uint32)type == materialType)
                break;
        }
    }
    UpdateColorShiftMatrix();
}

void Color::UpdateColorShiftMatrix()
{
    m_matrix = Matrix::Identity;

    if (Brightness != 0.0f || Contrast != 1.0f)
    {
        auto const offset = (2.0f * Brightness + 1.0f - Contrast) * (128.0f / 255.0f);
        m_matrix *= Matrix
        {
            Contrast, 0.0f,     0.0f,     0.0f,
            0.0f,     Contrast, 0.0f,     0.0f,
            0.0f,     0.0f,     Contrast, 0.0f,
            offset,   offset,   offset,   1.0f,
        };
    }

    if (Hue != 0.0f || Saturation != 1.0f || Lightness != 1.0f)
    {
        static constexpr Matrix RGB2HSL
        {
             0.70710701f, -0.40824801f, 0.57735002f, 0.0f,
             0.0f,         0.81649703f, 0.57735002f, 0.0f,
            -0.70710701f, -0.40824801f, 0.57735002f, 0.0f,
             0.0f,         0.0f,        0.0f,        1.0f,
        };
        static constexpr Matrix HSL2RGB
        {
             0.70710701f, 0.0f,        -0.70710701f, 0.0f,
            -0.40824801f, 0.81649703f, -0.40824801f, 0.0f,
             0.57735002f, 0.57735002f,  0.57735002f, 0.0f,
             0.0f,        0.0f,         0.0f,        1.0f,
        };

        auto const sinHue = std::sin(Hue);
        auto const cosHue = std::cos(Hue);
        m_matrix *= RGB2HSL;
        m_matrix *= Matrix
        {
            cosHue * Saturation,  sinHue * Saturation, 0.0f,       0.0f,
            -sinHue * Saturation, cosHue * Saturation, 0.0f,       0.0f,
            0.0f,                 0.0f,                Lightness,  0.0f,
            0.0f,                 0.0f,                0.0f,       1.0f,
        };
        m_matrix *= HSL2RGB;
    }
}

void Pixel::ColorShift(Pixel source, Color const& colorShift, byte mask)
{
    if (mask)
    {
        Pixel p = colorShift.GetColorShifted(source);
        p.A = source.A;
        Cut(p, mask, false);
    }
}

void Pixel::Cut(Pixel source, byte maskByte, bool sourceAlphaTest)
{
    auto const mask = maskByte / 255.0f;
    auto const r = R / 255.0f;
    auto const g = G / 255.0f;
    auto const b = B / 255.0f;
    auto const sourceR = source.R / 255.0f;
    auto const sourceG = source.G / 255.0f;
    auto const sourceB = source.B / 255.0f;
    auto const sourceA = source.A / 255.0f;
    auto const sourceMix = mask;//(sourceAlphaTest ? sourceA > 0.25f ? 1.0f : 0.0f : std::clamp(sourceA * 2, 0.0f, 1.0f)) * mask;
    auto const destMix = 1.0f - mask;
    R = std::clamp(r * destMix + sourceR * sourceMix, 0.0f, 1.0f) * 255;
    G = std::clamp(g * destMix + sourceG * sourceMix, 0.0f, 1.0f) * 255;
    B = std::clamp(b * destMix + sourceB * sourceMix, 0.0f, 1.0f) * 255;
    // TODO: Alpha
}

void BlitRectSet::AddRects(BlitOverlap& overlap, uint32 baseIndex) const
{
    for (auto index = RectIndex[baseIndex], term = RectIndex[baseIndex + 1]; index < term; ++index)
        overlap.Rects.emplace_back(Rects[index]);
}

BlitOverlap BlitRectSet::GetOverlap(ComponentType baseRegion, std::bitset<32> hideFlags, std::bitset<32> fileDataHideFlags, bool fileDataHasMeshOverlap) const
{
    BlitOverlap result;
    auto addRects = [this, &result](uint32 baseIndex) { AddRects(result, baseIndex); };

    // Add rects with actual new textures
    switch (baseRegion)
    {
        using enum ComponentType;
        case BodyChest:     addRects(12); break;
        case BodyFeet:      addRects(13); break;
        case BodyHands:     addRects(14); break;
        case BodyLegs:      addRects(15); break;
        case HeadBeard:     addRects(11); addRects(9); break;
        case HeadFace:      addRects(9);  break;
        case HeadHair:      addRects(10); addRects(9); if (!hideFlags.test(std::to_underlying(HideFlagsBits::HeadHornsOverlap))) addRects(11); break;
        case HeadHorns:     addRects(11); break;
        case ItemBoots:     addRects(3);  if (!hideFlags.test(std::to_underlying(HideFlagsBits::ItemBootsOverlap)) && fileDataHasMeshOverlap) addRects(2); break;
        case ItemCoat:      addRects(0);  break;
        case ItemGloves:    addRects(4);  if (!hideFlags.test(std::to_underlying(HideFlagsBits::ItemGlovesOverlap)) && fileDataHasMeshOverlap) addRects(5); break;
        case ItemHelm:      addRects(6);  break;
        case ItemLeggings:  addRects(1);  break;
        case ItemMasque:    addRects(7);  break;
        case ItemShoulders: addRects(8);  break;
    }

    // Add rects with black overlay for hidden slots
    using enum HideFlagsBits;
    static constexpr HideFlagsBits rectIndexToHideBit[]
    {
        ItemCoat,
        ItemLeggings,
        ItemBootsOverlap,
        ItemBoots,
        ItemGloves,
        ItemGlovesOverlap,
        ItemHelm,
        ItemMasque,
        ItemShoulders,
        HeadFace,
        HeadHair,
        HeadHornsOverlap,
        BodyChest,
        BodyFeet,
        BodyHands,
        BodyLegs,
    };
    for (auto const [index, bit] : rectIndexToHideBit | std::views::enumerate)
        if (fileDataHideFlags.test(std::to_underlying(bit)))
            addRects(index);

    return result;
}

RaceData const* RaceData::GetRefRace() const
{
    if (Token64 const variantRefRace = (*this)["variantRefRace"])
        return &G::Game.Composite.GetRaceSexData(variantRefRace);

    return nullptr;
}

}
