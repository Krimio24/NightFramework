#ifndef NIGHT_VIDEO_SPRITE_H
#define NIGHT_VIDEO_SPRITE_H

#include "night_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NightVideoSprite NightVideoSprite;

typedef enum NightVideoSpriteStatus {
    NIGHT_VIDEO_SPRITE_EMPTY = 0,
    NIGHT_VIDEO_SPRITE_READY,
    NIGHT_VIDEO_SPRITE_PLAYING,
    NIGHT_VIDEO_SPRITE_PAUSED,
    NIGHT_VIDEO_SPRITE_ENDED,
    NIGHT_VIDEO_SPRITE_ERROR
} NightVideoSpriteStatus;

/* Video paths use the same asset namespace as night_asset_read(). */
NIGHT_API NightVideoSprite* night_video_sprite_create(void);
NIGHT_API void night_video_sprite_destroy(NightVideoSprite* sprite);
NIGHT_API bool night_video_sprite_load(NightVideoSprite* sprite,
                                       const char* asset_path);

NIGHT_API bool night_video_sprite_play(NightVideoSprite* sprite, bool loop);
NIGHT_API void night_video_sprite_pause(NightVideoSprite* sprite);
NIGHT_API void night_video_sprite_resume(NightVideoSprite* sprite);
NIGHT_API void night_video_sprite_stop(NightVideoSprite* sprite);
NIGHT_API bool night_video_sprite_seek(NightVideoSprite* sprite, double seconds);

NIGHT_API void night_video_sprite_update(NightVideoSprite* sprite,
                                         float delta_time);
NIGHT_API void night_video_sprite_set_position(NightVideoSprite* sprite,
                                               float x, float y);
NIGHT_API bool night_video_sprite_set_size(NightVideoSprite* sprite,
                                           float width, float height);
NIGHT_API void night_video_sprite_draw(const NightVideoSprite* sprite);

NIGHT_API NightVideoSpriteStatus
night_video_sprite_status(const NightVideoSprite* sprite);
NIGHT_API double night_video_sprite_time(const NightVideoSprite* sprite);
NIGHT_API double night_video_sprite_duration(const NightVideoSprite* sprite);
NIGHT_API const char* night_video_sprite_error(const NightVideoSprite* sprite);

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_VIDEO_SPRITE_H */
