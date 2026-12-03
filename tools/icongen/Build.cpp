#include "Icons.h"

namespace icons {

Table build()
{
    Table t;
    t.reserve(420);
    addTools(t);
    addShapes(t);
    addStandard(t);
    addPage(t);
    addText(t);
    addObject(t);
    addColour(t);
    addContent(t);
    addPanels(t);
    addActions(t);
    return t;
}

} // namespace icons
