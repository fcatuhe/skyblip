#include "products/skyblip_go/pages/installing.h"

namespace skyblip::go {

void draw_installing(ui::Canvas& canvas) {
    draw_heading(canvas, kInstallingTitle, Heading::Interrupt);
    draw_body(canvas, Heading::Interrupt, false, kInstallingBody, kInstallingBodyRows);
}

void draw_receiving(ui::Canvas& canvas) {
    draw_heading(canvas, kReceivingTitle, Heading::Interrupt);
    draw_body(canvas, Heading::Interrupt, true, kReceivingBody, kReceivingBodyRows);
    draw_keys(canvas, {"", kReceivingCancelVerb});
}

}
