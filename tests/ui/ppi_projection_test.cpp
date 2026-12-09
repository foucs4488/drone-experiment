#include "radar_view.h"

#include <QApplication>
#include <QLineF>
#include <QMouseEvent>
#include <cmath>
#include <iostream>
#include <limits>

using radar::ui::RadarView;
using radar::ui::TrackItem;

namespace {
int failures = 0;

void check(bool ok, const char *name) {
    std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
    failures += !ok;
}

quint16 click(RadarView &view, const QPointF &position) {
    quint16 selected = 0;
    const auto connection = QObject::connect(&view, &RadarView::trackClicked,
                                              &view, [&](quint16 id) { selected = id; });
    QMouseEvent event(QEvent::MouseButtonPress, position, view.mapToGlobal(position),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&view, &event);
    QObject::disconnect(connection);
    return selected;
}
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    RadarView view;
    view.resize(520, 520);
    view.setMaxRangeMeters(1000.0f);
    view.show();
    const QPointF center(260, 260);

    TrackItem track;
    track.trackId = 17;
    track.distance = 600.0f;
    track.rawDistance = 604.0f;
    track.rawAzimuth = 270.2f;
    track.rawElevation = 89.7f;
    track.elevation = 90.0f;
    track.azimuth = 270.0f;
    view.setTracks({track});
    const auto oldOffset = view.mapToScreen(track.distance, track.azimuth) - center;
    std::cout << "Slant-only west/east offsets at 600 m: " << oldOffset.x()
              << " / " << -oldOffset.x() << " px\n";
    check(click(view, center) == 17, "zenith selectable at center");
    check(click(view, center + oldOffset) == 0, "old slant-only position is empty");

    track.elevation = -90.0f;
    track.azimuth = 90.0f;
    view.setTracks({track});
    check(click(view, center) == 17, "nadir selectable at center");
    const auto &stored = view.tracks().first();
    check(stored.distance == 600.0f && stored.rawDistance == 604.0f &&
              stored.rawAzimuth == 270.2f && stored.rawElevation == 89.7f,
          "track and original polar fields preserved");

    track.elevation = float(std::atan2(600.0, 1.0) * 180.0 / std::acos(-1.0));
    track.distance = float(std::hypot(600.0, 1.0));
    track.azimuth = 270.0f;
    const auto west = view.trackScreenPosition(track);
    track.azimuth = 90.0f;
    const auto east = view.trackScreenPosition(track);
    check(west && east && west->x() < center.x() && east->x() > center.x() &&
              std::abs(QLineF(*west, *east).length() - 0.42) < 0.002,
          "two meters across the center project to 0.42 logical pixels");

    track.distance = 900.0f;
    track.elevation = 0.0f;
    track.azimuth = 359.99f;
    const auto beforeNorth = view.trackScreenPosition(track);
    track.azimuth = 0.01f;
    const auto afterNorth = view.trackScreenPosition(track);
    check(beforeNorth && afterNorth && QLineF(*beforeNorth, *afterNorth).length() < 0.07,
          "azimuth wrap remains continuous");

    track.distance = 1200.0f;
    track.elevation = 60.0f;
    track.azimuth = 90.0f;
    view.setTracks({track});
    check(click(view, view.mapToScreen(600.0f, 90.0f)) == 17,
          "horizontal range controls symbols and picking");

    track.distance = std::numeric_limits<float>::quiet_NaN();
    view.setTracks({track});
    check(click(view, center) == 0, "nonfinite range cannot be picked");
    return failures != 0;
}
