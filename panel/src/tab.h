// The panel as a tab of the Right Zone. Every project window that shows it has a canvas of its own.
#pragma once
#include <map>
#include <memory>

#include "view.h"

namespace cunductor::panel {

class Tab {
public:
    // seen: one has come on the screen. Called from the core's window handling, as onClick is.
    Tab(const CuHost* host, View::OnClick onClick, std::function<void()> seen, std::function<void(const char*, int)> light);
    ~Tab();                                     // the core takes the tab itself away after CubaysModExit
    Tab(const Tab&) = delete;
    Tab& operator=(const Tab&) = delete;

    void set(const PanelView& v);
    bool isOpen() const;                        // one is on the screen, in whichever project's window
    bool inSight() const;                       // that of the active project
    bool drawn() const;                         // what was told last is on every one on the screen

private:
    static CuCanvasClass canvasClass();
    void created(CuCanvas c);
    void destroyed(CuCanvas c);
    View* of(CuCanvas c) const;
    bool ofActiveProject(CuCanvas c) const;
    PanelView dataFor(CuCanvas c) const;

    const CuHost* H;
    View::OnClick onClick_;
    std::function<void()> seen_;
    PanelView data_;
    std::function<void(const char*, int)> light_;
    int lastLight_ = -1;
    void updateLight(const PanelView& v);
    std::map<CuCanvas, std::unique_ptr<View>> views_;
};

}  // namespace cunductor::panel
