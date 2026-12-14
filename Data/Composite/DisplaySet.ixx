export module GW2Viewer.Data.Composite.DisplaySet;
import GW2Viewer.Common.Token64;
import std;

export namespace GW2Viewer::Data::Composite
{

struct DisplaySet
{
    struct Variant
    {
        Token64 Token;
    };
    struct Components
    {
        std::vector<Token64> Tokens;
    };

    Token64 CompositeToken;
    std::variant<Variant, Components> Contents;
};

}
