module GW2Viewer.Data.Model;
import :Texture;
import GW2Viewer.Data.Game;

namespace GW2Viewer::Data::Model
{

Texture::Texture(uint32 fileID) : m_fileID(fileID), m_bestFileID(fileID)
{
    if (auto const file = G::Game.Archive.GetFileEntry(m_fileID))
        m_bestFileID = file->GetBestVersion().ID;
}

ID3D11ShaderResourceView* Texture::GetShaderResourceView(ID3D11ShaderResourceView* fallback)
{
    if (m_bestFileID)
        if (auto const texture = G::Game.Texture.Get(m_bestFileID))
            return (ID3D11ShaderResourceView*)texture->Texture->Handle.GetTexID();

    if (m_texture)
        return (ID3D11ShaderResourceView*)m_texture->Handle.GetTexID();

    return fallback;
}

}
