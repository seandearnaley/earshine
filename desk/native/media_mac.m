// macOS: the keys on the keyboard, on headphones and in Control Center, and what it shows there.
#include "desk.h"
#import <MediaPlayer/MediaPlayer.h>

static BOOL ready;

static void when(MPRemoteCommand *command, enum key key) {
    [command addTargetWithHandler:^(MPRemoteCommandEvent *e) {
        (void)e;
        desk_key(key);
        return MPRemoteCommandHandlerStatusSuccess;
    }];
}

static void begin(void) {
    MPRemoteCommandCenter *c = MPRemoteCommandCenter.sharedCommandCenter;
    when(c.playCommand, KEY_PLAY);
    when(c.pauseCommand, KEY_PAUSE);
    when(c.togglePlayPauseCommand, KEY_TOGGLE);
    when(c.stopCommand, KEY_STOP);
    when(c.nextTrackCommand, KEY_NEXT);
    when(c.previousTrackCommand, KEY_PREVIOUS);
    [c.changePlaybackPositionCommand addTargetWithHandler:^(MPRemoteCommandEvent *e) {
        desk_seek(((MPChangePlaybackPositionCommandEvent *)e).positionTime);
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    ready = YES;
}

void desk_show(const Music *m) {
    @autoreleasepool {
        if (!ready && m) begin();
        if (!ready) return;
        MPNowPlayingInfoCenter *i = MPNowPlayingInfoCenter.defaultCenter;
        if (!m) {
            i.nowPlayingInfo = nil;
            i.playbackState = MPNowPlayingPlaybackStateStopped;
            return;
        }
        i.nowPlayingInfo = @{
            MPMediaItemPropertyTitle: @(m->title) ?: @"",
            MPMediaItemPropertyArtist: @(m->artist) ?: @"",
            MPMediaItemPropertyAlbumTitle: @(m->album) ?: @"",
            MPMediaItemPropertyPlaybackDuration: @(m->seconds),
            MPNowPlayingInfoPropertyElapsedPlaybackTime: @(m->at),
            MPNowPlayingInfoPropertyPlaybackRate: @(m->runs ? 1.0 : 0.0),
            MPNowPlayingInfoPropertyMediaType: @(MPNowPlayingInfoMediaTypeAudio),
        };
        i.playbackState = m->runs ? MPNowPlayingPlaybackStatePlaying : MPNowPlayingPlaybackStatePaused;
    }
}

void desk_end(void) {
    if (!ready) return;
    desk_show(NULL);
    MPRemoteCommandCenter *c = MPRemoteCommandCenter.sharedCommandCenter;
    for (MPRemoteCommand *k in @[c.playCommand, c.pauseCommand, c.togglePlayPauseCommand, c.stopCommand, c.nextTrackCommand,
                                 c.previousTrackCommand, c.changePlaybackPositionCommand]) [k removeTarget:nil];
    ready = NO;
}

void es_desk_fake_bus(const uint8_t *address, size_t len) { (void)address, (void)len; }
