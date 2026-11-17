#pragma once

#include <AY2D/LipSyncTrack2D.h>
#include <AYEntity/SpriteClipPresenter2D.h>

#include <cmath>
#include <string_view>

namespace ayt::entity {

/// Place a mouth PNG on a named socket of the source Sprite clip. Pass a
/// texture asset key resolved by the host and that image's full pixel size.
/// The socket is a sibling of the character visual under the unit-scale
/// actor; the mouth is the socket's visual child. Missing sockets hide it.
inline bool presentLipSyncAttachment2D(const ay2d::SpriteClipPlayer2D& actor,
    std::string_view socket, float unitsPerPixel, bool mirrorX,
    const ay2d::LipSyncMouth2D* mouth, std::string_view textureKey,
    std::uint32_t width, std::uint32_t height, Transform& socketTransform,
    Transform& mouthTransform, SpriteComponent& sprite) {
    if (!mouth || textureKey.empty() || width == 0 || height == 0 ||
        !std::isfinite(unitsPerPixel) || unitsPerPixel <= 0 ||
        !presentSpriteClipSocket2D(actor, socket, unitsPerPixel, mirrorX, socketTransform)) {
        sprite.visible = false;
        return false;
    }
    const float centerX = (0.5f * width - mouth->pivot[0]) * unitsPerPixel;
    const float centerY = (mouth->pivot[1] - 0.5f * height) * unitsPerPixel;
    if (sprite.texturePath != textureKey) {
        sprite.texturePath = textureKey;
        sprite.residentAlbedoTextureId = 0;
    }
    sprite.sourceRectMin = {0, 0};
    sprite.sourceRectMax = {1, 1};
    sprite.flip = (sprite.flip & ~1) | (mirrorX ? 1 : 0);
    mouthTransform.setPresentationPose({mirrorX ? -centerX : centerX, centerY, mouthTransform.position.z},
        mouthTransform.rotation);
    mouthTransform.setScale(width * unitsPerPixel, height * unitsPerPixel, mouthTransform.scale.z);
    sprite.visible = true;
    return true;
}

} // namespace ayt::entity
