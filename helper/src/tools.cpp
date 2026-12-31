#include "tool.h"

namespace cunductor::helper {

namespace tools {
extern const Tool context;
extern const Tool project;
extern const Tool plugin;
extern const Tool channel;
extern const Tool notes;
extern const Tool song;
extern const Tool audio;
extern const Tool find;
extern const Tool task;
extern const Tool stepTexts;
extern const Tool taskStatus;
extern const Tool taskStop;
extern const Tool done;
extern const Tool history;
extern const Tool putBack;
extern const Tool editHistory;
extern const Tool changes;
extern const Tool play;
extern const Tool show;
extern const Tool listen;
extern const Tool hear;
extern const Tool meters;
}

const std::vector<Tool>& allTools()
{
    static const std::vector<Tool> list = { tools::context, tools::project, tools::plugin, tools::channel, tools::notes, tools::song, tools::audio, tools::find, tools::task, tools::stepTexts, tools::taskStatus, tools::taskStop, tools::done, tools::history, tools::putBack, tools::editHistory, tools::changes, tools::play, tools::show, tools::listen, tools::hear, tools::meters };
    return list;
}

} // namespace cunductor::helper
