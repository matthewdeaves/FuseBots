/*
 * poses.c -- Which picture shows a player pose, for both renderers.
 */
#include "renderer.h"
#include "artdefs.h"
#include "coredefs.h"

short Renderer_BigColumn(short pose)
{
    /* the dance has six poses, the big jump four */
    static const unsigned char kJump[ART_WIN_FRAMES] = { 0, 1, 2, 2, 3, 0 };
    /* breathe, blink, and the two looks round, which are not seen face on */
    static const unsigned char kIdle[ART_IDLE_FRAMES] = { 2, 1, 0, 0 };

    if (pose >= ART_CARD_LOSE && pose < ART_CARD_LOSE + ART_BIG_LOSE_FRAMES)
        return (short)(ART_BIG_LOSE + pose - ART_CARD_LOSE);
    if (pose >= ART_POSE_IDLE && pose < ART_POSE_IDLE + ART_IDLE_FRAMES)
        return (short)(ART_BIG_IDLE + kIdle[pose - ART_POSE_IDLE]);
    if (pose >= ART_POSE_WIN && pose < ART_POSE_WIN + ART_WIN_FRAMES)
        return (short)(ART_BIG_WIN + kJump[pose - ART_POSE_WIN]);
    return (short)(pose == ART_POSE_STAND(DIR_DOWN) ? ART_BIG_IDLE : -1);
}

short Renderer_SmallPose(short pose)
{
    return (short)(pose >= ART_CARD_LOSE ? ART_POSE_DEATH + 1 : pose);
}
