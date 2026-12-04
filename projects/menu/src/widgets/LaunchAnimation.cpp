#include "LaunchAnimation.hpp"
#include <nxui/core/Renderer.hpp>
#include <algorithm>
#include <cmath>

namespace {

nxui::Rect centeredCoverSource(const nxui::Texture& texture,
                               const nxui::Rect& destination) {
    const float sourceWidth = static_cast<float>(texture.width());
    const float sourceHeight = static_cast<float>(texture.height());
    if (sourceWidth <= 0.f || sourceHeight <= 0.f ||
        destination.width <= 0.f || destination.height <= 0.f)
        return {0.f, 0.f, sourceWidth, sourceHeight};

    const float sourceAspect = sourceWidth / sourceHeight;
    const float targetAspect = destination.width / destination.height;
    if (sourceAspect > targetAspect) {
        const float croppedWidth = sourceHeight * targetAspect;
        return {(sourceWidth - croppedWidth) * 0.5f, 0.f,
                croppedWidth, sourceHeight};
    }
    const float croppedHeight = sourceWidth / targetAspect;
    return {0.f, (sourceHeight - croppedHeight) * 0.5f,
            sourceWidth, croppedHeight};
}

nxui::Rect posterFrameInTile(const nxui::Rect& tile) {
    // Match single-row poster cells: 2:3, centered inside the source tile.
    constexpr float kPosterAspect = 2.f / 3.f;
    if (tile.width <= 1.f || tile.height <= 1.f)
        return tile;
    float w = tile.width;
    float h = w / kPosterAspect;
    if (h > tile.height) {
        h = tile.height;
        w = h * kPosterAspect;
    }
    return {tile.x + (tile.width - w) * 0.5f,
            tile.y + (tile.height - h) * 0.5f, w, h};
}

} // namespace


void LaunchAnimation::start(const nxui::Rect& from, const nxui::Texture* tex, float cornerRadius,
                            const nxui::Color& panelColor, const nxui::Color& borderColor,
                            uint64_t titleId, AccountUid uid,
                            LaunchCallback onLaunch, nxui::VoidCallback onDone,
                            bool preservePosterAspect)
{
    m_from         = preservePosterAspect ? posterFrameInTile(from) : from;
    m_tex          = tex;
    m_cornerRadius = cornerRadius;
    m_panelColor   = panelColor;
    m_borderColor  = borderColor;
    m_titleId      = titleId;
    m_uid          = uid;
    m_onLaunch     = std::move(onLaunch);
    m_onDone       = std::move(onDone);
    m_timer        = 0.f;
    m_playing      = true;
    m_resume       = false;
    m_launched     = false;
    m_doneCalled   = false;
    m_postLaunchHold = false;

    // Keep the source aspect (square icons stay square; posters stay 2:3).
    // Posters get a larger zoom so they can cover the clock and title caption.
    const bool poster = preservePosterAspect
        || m_from.height > m_from.width * 1.15f;
    const float zoomScale = poster ? 2.55f : 1.8f;
    const bool portrait = m_canvasH > m_canvasW + 0.5f;
    const float maxW = m_canvasW * (portrait ? (poster ? 0.72f : 0.62f)
                                             : (poster ? 0.42f : 0.55f));
    const float maxH = m_canvasH * (portrait ? (poster ? 0.48f : 0.42f)
                                             : (poster ? 0.92f : 0.72f));
    float tw = std::max(1.f, m_from.width) * zoomScale;
    float th = std::max(1.f, m_from.height) * zoomScale;
    const float fit = std::min(1.f, std::min(maxW / tw, maxH / th));
    tw *= fit;
    th *= fit;
    m_target = {(m_canvasW - tw) * 0.5f, (m_canvasH - th) * 0.5f, tw, th};
}

void LaunchAnimation::startResume(nxui::VoidCallback onDone) {
    m_from = {};
    m_target = {};
    m_tex = nullptr;
    m_titleId = 0;
    m_uid = {};
    m_onLaunch = {};
    m_onDone = std::move(onDone);
    m_timer = 0.f;
    m_playing = true;
    m_resume = true;
    m_launched = false;
    m_doneCalled = false;
    m_postLaunchHold = false;
}

void LaunchAnimation::onUpdate(float dt) {
    if (!m_playing) return;
    m_timer += dt;

    if (m_resume) {
        if (m_timer >= kResumeTotalDur) {
            if (!m_doneCalled) {
                m_doneCalled = true;
                if (m_onDone)
                    m_onDone();
                m_postLaunchHold = true;
            }
            // Keep black briefly after the resume command so the menu does not
            // flash back while the applet is handing off.
            if (!m_postLaunchHold || m_timer >= kResumeTotalDur + 0.08f)
                m_playing = false;
        }
        return;
    }

    if (m_timer >= kTotalDur) {
        if (!m_launched) {
            m_launched = true;
            if (m_titleId != 0 && m_onLaunch) {
                m_onLaunch(m_titleId, m_uid);
                m_postLaunchHold = true;
            }
        }
        if (!m_doneCalled) {
            m_doneCalled = true;
            if (m_onDone) {
                m_onDone();
                m_postLaunchHold = true;
            }
        }
        if (!m_postLaunchHold || m_timer >= kTotalDur + kPostLaunchBlackHold) {
            m_playing = false;
        }
    }
}

void LaunchAnimation::onRender(nxui::Renderer& ren) {
    if (!m_playing) return;

    if (m_resume) {
        float alpha = 1.f;
        if (m_timer < kResumeFadeDur)
            alpha = nxui::Easing::outCubic(std::min(m_timer / kResumeFadeDur, 1.f));
        ren.drawRect({0, 0, m_canvasW, m_canvasH}, nxui::Color(0, 0, 0, alpha));
        return;
    }

    const float t = m_timer;
    const float artEnd = kZoomDur + kHoldDur + kFadeDur;
    const float show = nxui::Easing::outCubic(std::min(t / 0.32f, 1.f));
    float blackAlpha = 0.f;
    if (t >= artEnd)
        blackAlpha = std::min((t - artEnd) / kBlackDur, 1.f);

    // Dissolve HOME chrome and any open overlay under the launch artwork.
    ren.drawRect({0, 0, m_canvasW, m_canvasH}, nxui::Color(0, 0, 0, 0.28f * show));
    const nxui::Rect screen{0, 0, m_canvasW, m_canvasH};
    if (m_background && m_background->valid()) {
        ren.drawTextureSub(m_background, centeredCoverSource(*m_background, screen),
                           screen, nxui::Color::white().withAlpha(show));
    } else if (m_tex && m_tex->valid()) {
        ren.drawTextureSub(m_tex, centeredCoverSource(*m_tex, screen), screen,
                           nxui::Color::white().withAlpha(show));
    }
    if (m_logo && m_logo->valid()) {
        const float maxW = std::min(m_canvasW * 0.34f, 430.f);
        const float maxH = std::min(m_canvasH * 0.24f, 180.f);
        const float fit = std::min(maxW / std::max(1.f, static_cast<float>(m_logo->width())),
                                   maxH / std::max(1.f, static_cast<float>(m_logo->height())));
        const float logoW = static_cast<float>(m_logo->width()) * fit;
        const float logoH = static_cast<float>(m_logo->height()) * fit;
        const nxui::Rect logo{48.f, m_canvasH - logoH - 42.f, logoW, logoH};
        const float logoIn = nxui::Easing::outCubic(std::min(t / 0.38f, 1.f));
        ren.drawTexture(m_logo, logo, nxui::Color::white().withAlpha(logoIn));
    }
    if (blackAlpha > 0.f)
        ren.drawRect(screen, nxui::Color(0, 0, 0, blackAlpha));
}
