#pragma once
#include <optional>
#include <string>
#include <string_view>
namespace gma2port {
// Bounded subset of official 3.9 commands. Width 1 represents Interleave Off.
// Column in a typed X.W operand is one-based; cursor positions are zero-based.
enum class MatricksRouteAction {Next,Previous,NextRow,PreviousRow,All,AllRows,Toggle,Enable,Disable,
                                Reset,Interleave,InterleaveColumn,WidthUp,WidthDown};
struct MatricksRouteCommand {
    MatricksRouteAction action=MatricksRouteAction::Next;
    unsigned width=1,column=0;
};
struct MatrixCommandParse {
    bool recognized=false;
    std::optional<MatricksRouteCommand> command;
    std::string diagnostic;
};
[[nodiscard]] MatrixCommandParse parse_matricks_route(std::string_view);
} // namespace gma2port
