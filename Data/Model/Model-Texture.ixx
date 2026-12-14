export module GW2Viewer.Data.Model:Texture;
import :Common;
import GW2Viewer.Data.Texture;

export namespace GW2Viewer::Data::Model
{

struct Texture
{
    Texture() { }
    Texture(uint32 fileID);
    Texture(Data::Texture::Texture const* texture) : m_texture(texture) { }

    ID3D11ShaderResourceView* GetShaderResourceView(ID3D11ShaderResourceView* fallback = nullptr);

    operator bool() const { return m_bestFileID || m_texture; }

private:
    uint32 m_fileID = 0;
    uint32 m_bestFileID = 0;
    Data::Texture::Texture const* m_texture = nullptr;
};

}
