#include "radar_view.h"

#include <QApplication>
#include <QImage>
#include <QTimer>
#include <iostream>

namespace {
class ObservedView : public radar::ui::RadarView {
public:
    int paints = 0;

protected:
    void paintEvent(QPaintEvent *event) override {
        ++paints;
        RadarView::paintEvent(event);
    }
};
} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    ObservedView view;
    view.resize(520, 520);
    view.show();
    const QImage empty = view.grab().toImage();

    radar::ui::TrackItem track;
    track.trackId = 1;
    track.distance = 1600;
    track.azimuth = 36;
    track.lostCount = 1; // A lost sample does not generate a fresh trail.
    using namespace radar::ui::SymbolStyle;
    track.receivedAtMs = monotonicNowMs() - kStaleMs - kFadeMs + 2300;
    view.setTracks({track});
    const QImage initial = view.grab().toImage();
    const int initialPaints = view.paints;
    bool progressing = false;
    QTimer::singleShot(950, &app, [&] {
        progressing = view.paints >= initialPaints + 2 && view.grab().toImage() != initial;
    });
    QTimer::singleShot(2700, &app, [&] {
        const bool ok = initial != empty && progressing && view.grab().toImage() == empty;
        std::cout << (ok ? "Track faded without data or sweep\n" : "Track aging failed\n");
        app.exit(ok ? 0 : 1);
    });
    return app.exec();
}
