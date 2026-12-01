#include "core/annunciation/call.h"

namespace skyblip::annunciation {

Follower::Heard Follower::follow(const FollowedCall& followed) {
    if (leader_ != followed.leader) lose();
    leader_ = followed.leader;
    const Call& call = followed.call;
    Heard heard{};
    heard.announced = heard_ && *heard_ != call.announcement;
    heard_ = call.announcement;
    if (dismissed_ == call.announcement) return Heard{};
    heard.level = call.announcing;
    heard.undismissed = call.undismissed;
    return heard;
}

void Follower::dismiss() {
    if (heard_) dismissed_ = heard_;
}

void Follower::lose() {
    leader_.reset();
    heard_.reset();
    dismissed_.reset();
}

}
