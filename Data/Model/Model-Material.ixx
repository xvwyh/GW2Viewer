export module GW2Viewer.Data.Model:Material;
import :Common;

export namespace GW2Viewer::Data::Model
{

struct Material
{
    explicit Material(Scene* scene) : m_scene(scene) { }

    void Bind();
    void Debug();

    void CreateBasic();
    void CreateDebugShapes();

    auto GetAlphaTestTransparency() const { return m_alphaTestTransparency; }
    void SetAlphaTestTransparency(bool enabled) { m_alphaTestTransparency = enabled; }
    auto GetBackFaceCulling() const { return m_backFaceCulling; }
    void SetBackFaceCulling(bool enabled) { m_backFaceCulling = enabled; }
    auto GetVertexColor() const { return m_vertexColor; }
    void SetVertexColor(bool enabled) { m_vertexColor = enabled; }

private:
    Scene* m_scene;
    bool m_alphaTestTransparency = false;
    bool m_debugShapesMaterial = false;
    bool m_backFaceCulling = true;
    bool m_vertexColor = false;

    ComPtr<ID3D11VertexShader> m_vertexShader;
    ComPtr<ID3D11PixelShader> m_pixelShader;
    ComPtr<ID3D11InputLayout> m_inputLayout;
    ComPtr<ID3D11RasterizerState> m_rasterizerState;
    ComPtr<ID3D11RasterizerState> m_rasterizerStateCulling;
    ComPtr<ID3D11BlendState> m_blendState;
    ComPtr<ID3D11SamplerState> m_samplerState;
    Graphics::Buffer m_constantBuffer;
};

}
