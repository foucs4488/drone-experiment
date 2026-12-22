#include "radar_protocol.h"
#include <QByteArray>
#include <iostream>
#include <limits>

#define CHECK(x) do { if(!(x)) { std::cerr << "Failed: " #x << " at line " << __LINE__ << '\n'; return 1; } } while(false)
using namespace radar::protocol;
int main() {
    QString error;
    const auto command=makeSimpleCommand(0x1004,1,0x42,&error);
    CHECK(error.isEmpty());
    CHECK(command.toHex()=="4852474b3300701700000000000000000410000000000000000000420000000001000000000000000000000000000000000000");
    auto f=decodeFrame(command,&error);
    CHECK(f && f->header.messageId==0x1004 && f->header.sequence==0x42 && f->payload.size()==17);
    auto changed=command; changed[0]='X'; CHECK(!decodeFrame(changed));
    changed=command.left(31); CHECK(!decodeFrame(changed));
    changed=command; changed[4]=0; CHECK(!decodeFrame(changed));
    changed=command; changed[24]=1; CHECK(!decodeFrame(changed));
    changed=command; changed[26]=1; CHECK(!decodeFrame(changed));
    changed=command; changed[changed.size()-1]=1; CHECK(!decodeFrame(changed));
    CHECK(makeSimpleCommand(0x1006,1,0,&error).isEmpty());
    CHECK(makeSimpleCommand(0x1004,2,0,&error).isEmpty());
    CHECK(makeQuery(0x2092,0,&error).isEmpty());
    CHECK(!makeQuery(0x2012,0,&error).isEmpty());
    const auto quietBytes = encodeSilentZoneConfig({36000, 100}, {}, &error);
    CHECK(quietBytes.size() == 54 && quietBytes.mid(32, 4).toHex() == "a08c6400");
    auto quietFrame = decodeFrame(quietBytes, &error);
    CHECK(quietFrame);
    const auto quiet = parseSilentZoneConfig(*quietFrame, &error);
    CHECK(quiet && quiet->startHundredths == 36000 && quiet->endHundredths == 100);
    CHECK(!isSupportedCommand(*quietFrame));
    quietFrame->payload[0] = char(0xa1);
    CHECK(!parseSilentZoneConfig(*quietFrame));
    quietFrame->payload[0] = char(0xa0);
    quietFrame->payload[4] = char(1);
    CHECK(!parseSilentZoneConfig(*quietFrame));
    CHECK(encodeSilentZoneConfig({0, 36001}, {}, &error).isEmpty());
    TrackCommand request; request.action=1; request.targetNumber=0x12345678; request.distance=2.0f;
    auto tracking=makeTrackCommand(request,9,&error); CHECK(tracking.size()==75);
    CHECK(tracking.mid(33,4).toHex()=="78563412");
    auto trackingFrame=decodeFrame(tracking); CHECK(trackingFrame);
    auto trackingValue=parseTrackCommand(*trackingFrame); CHECK(trackingValue && trackingValue->targetNumber==0x12345678 && trackingValue->distance==2.0f);
    request.action=2; CHECK(makeTrackCommand(request,9,&error).isEmpty());
    const auto ackVector = QByteArray::fromHex(
        "4852474b35007017000000000000000000f00000000000000000004200000000"
        "041001000000000000000000000000000000000000");
    CHECK(makeAck(0x1004, 0x42, 1) == ackVector);
    for (int value : {-128,-2,-1,0,1,2,127}) {
        auto b=makeAck(0x1004,0x42,qint8(value)); auto frame=decodeFrame(b); CHECK(frame);
        auto ack=parseAck(*frame); CHECK(ack && ack->result==value && ack->commandId==0x1004 && ack->sequence==0x42);
        frame->payload[3]=1; CHECK(!parseAck(*frame));
    }
    FrameHeader h; h.sequence=5;
    TrackData track; track.trackId=0x1234; track.longitude=1.0; track.distance=2.0f; track.quality=88;
    auto trackBytes=encodeTrack(track,h,&error); CHECK(trackBytes.size()==142);
    // Independent fixed vectors transcribed from the documented offsets.
    const auto trackVector = QByteArray::fromHex(
        "4852474b8e007017000000000000000001300000000000000000000500000000"
        "0000000000000000000000000000000000000000003412000000000000f03f00"
        "0000000000000000000000000000400000000000000000000000000000000000"
        "0000000000000000000000005800000000000000000000000000000000000000"
        "0000000000000000000000000000");
    CHECK(trackBytes == trackVector);
    CHECK(trackBytes.mid(53,2).toHex()=="3412");
    CHECK(trackBytes.mid(55,8).toHex()=="000000000000f03f");
    auto trackFrame=decodeFrame(trackBytes); CHECK(trackFrame);
    auto parsedTrack=parseTrack(*trackFrame); CHECK(parsedTrack && parsedTrack->trackId==0x1234 && parsedTrack->longitude==1.0 && parsedTrack->distance==2.0f && parsedTrack->quality==88);
    // Independent wire input: quiet NaN at target longitude offset 55.
    auto badTrack = trackBytes;
    badTrack.replace(55, 8, QByteArray::fromHex("000000000000f87f"));
    const auto badTrackFrame = decodeFrame(badTrack);
    CHECK(badTrackFrame && !parseTrack(*badTrackFrame, &error) && !error.isEmpty());
    // V1.00.07, section 6.1. Mutate the wire independently of the writer.
    for (const auto [offset, invalid] : {std::pair{0, 2}, {71, 6}, {72, 4}, {73, 2}, {74, 3}, {76, 101}}) {
        auto bad = *trackFrame;
        bad.payload[offset] = char(invalid);
        CHECK(!parseTrack(bad, &error) && !error.isEmpty());
    }
    for (int offset : {43, 55, 77}) {
        auto bad = *trackFrame;
        bad.payload.replace(offset, 4, QByteArray::fromHex("000080bf"));
        CHECK(!parseTrack(bad, &error));
    }
    TrackData edge;
    edge.insValid = 1; edge.targetType = 5; edge.targetSize = 3; edge.pointType = 1;
    edge.trackType = 2; edge.lostCount = 255; edge.quality = 100; edge.azimuth = 360;
    CHECK(!encodeTrack(edge, h, &error).isEmpty());
    edge.trackType = 3;
    CHECK(encodeTrack(edge, h, &error).isEmpty());
    edge.trackType = 2; edge.speed = -1;
    CHECK(encodeTrack(edge, h, &error).isEmpty());
    track.quality = 101;
    CHECK(encodeTrack(track, h, &error).isEmpty());
    trackFrame->payload[trackFrame->payload.size()-1]=1; CHECK(!parseTrack(*trackFrame));
    StatusData status; status.state=0x14; status.range=1000; status.longitude=-1.0; status.frequency=15.75f; status.silentEnd=36000;
    auto statusBytes=encodeStatus(status,h,&error); CHECK(statusBytes.size()==200);
    const auto statusVector = QByteArray::fromHex(
        "4852474bc8007017000000000000000002300000000000000000000500000000"
        "000000001400e80300000000000000000000f0bf000000000000000000000000"
        "0000000000000000000000000000000000000000000000000000000000000000"
        "0000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000007c4100000000000000000000000000000000000000"
        "000000000000000000000000000000000000000000000000a08c000000000000"
        "0000000000000000");
    CHECK(statusBytes == statusVector);
    CHECK(statusBytes.mid(38,2).toHex()=="e803");
    auto statusFrame=decodeFrame(statusBytes); CHECK(statusFrame);
    auto parsedStatus=parseStatus(*statusFrame); CHECK(parsedStatus && parsedStatus->state==0x14 && parsedStatus->range==1000 && parsedStatus->longitude==-1.0 && parsedStatus->frequency==15.75f && parsedStatus->silentEnd==36000);
    // Independent wire input: little-endian double 128 at latitude offset 52.
    auto badStatus = statusBytes;
    badStatus.replace(52, 8, QByteArray::fromHex("0000000000006040"));
    const auto badStatusFrame = decodeFrame(badStatus);
    CHECK(badStatusFrame && !parseStatus(*badStatusFrame, &error) && !error.isEmpty());
    for (int offset : {4, 8, 9, 10, 11, 109}) {
        auto bad = *statusFrame;
        bad.payload[offset] = char(0xff);
        CHECK(!parseStatus(bad, &error));
    }
    for (int offset : {150, 152}) {
        auto bad = *statusFrame;
        bad.payload.replace(offset, 2, QByteArray::fromHex("a18c"));
        CHECK(!parseStatus(bad, &error));
    }
    status.silentStart = 36001;
    CHECK(encodeStatus(status, h, &error).isEmpty());
    status.silentStart = 0;
    status.frequency = std::numeric_limits<float>::infinity();
    CHECK(encodeStatus(status, h, &error).isEmpty());
    statusFrame->payload.chop(1); CHECK(!parseStatus(*statusFrame));
    Frame tooLarge; tooLarge.payload=QByteArray(65502,'x'); CHECK(encodeFrame(tooLarge,&error).isEmpty());
    std::cout << "Protocol checks passed\n"; return 0;
}
