#include "TitlePillWidget.hpp"
#include <nxui/core/Renderer.hpp>
#include <algorithm>

namespace {

void removeLastUtf8Codepoint(std::string& text) {
    if (text.empty()) return;
    std::size_t start = text.size() - 1;
    while (start > 0 &&
           (static_cast<unsigned char>(text[start]) & 0xC0u) == 0x80u)
        --start;
    text.erase(start);
}

std::string ellipsize(nxui::Font* font, const std::string& text, float maxWidth) {
    if (!font || font->measure(text).x <= maxWidth)
        return text;
    std::string fitted = text;
    constexpr const char* suffix = "...";
    while (!fitted.empty() && font->measure(fitted + suffix).x > maxWidth)
        removeLastUtf8Codepoint(fitted);
    return fitted.empty() ? suffix : fitted + suffix;
}

}

TitlePillWidget::TitlePillWidget() {
    setLiquidGlassEnabled(true);
    setForceLiquidGlass(true);
    setLiquidGlassShaderEnabled(true);
    setPanelOpacity(0.98f);
    setBorderWidth(0.f);
}

void TitlePillWidget::onRender(nxui::Renderer& ren) {
    if (m_rect.width <= 0.5f || m_rect.height <= 0.5f)
        return;
    nxui::GlassWidget::onRender(ren);
}

void TitlePillWidget::relayoutForCanvas() {
    if (!m_layoutInitialized || m_sourceText.empty() || !isVisible())
        return;
    const std::string text = m_sourceText;
    const std::string title = m_gameTitle;
    const std::string playtime = m_playtime;
    const bool gameInfo = m_gameInfo;
    m_sourceText.clear();
    m_layoutInitialized = false;
    if (gameInfo) setGameInfo(title, playtime, m_canvasWidth);
    else setText(text, m_canvasWidth);
}

void TitlePillWidget::setText(const std::string& text, float screenWidth) {
    m_gameInfo = false;
    m_gameTitle.clear();
    m_playtime.clear();
    if (screenWidth < 0.f)
        screenWidth = m_canvasWidth;
    if (m_sourceText == text && m_layoutInitialized)
        return;

    const bool wasVisible = isVisible();
    m_hideOnCollapse = false;
    setVisible(true);
    // Portrait 720 canvas: less side chrome inset than landscape 1280.
    const float sideInset = screenWidth >= 1000.f ? 420.f : 80.f;
    const float maxContentWidth = std::max(120.f, std::min(736.f, screenWidth - sideInset));
    m_sourceText = text;
    m_text = ellipsize(m_font, text, maxContentWidth);
    sizeToFit();
    setCornerRadius(m_rect.height * 0.5f);
    float targetW = m_rect.width;
    float targetX = (screenWidth - targetW) * 0.5f;

    if (!m_layoutInitialized) {
        m_layoutInitialized = true;
        m_animX.setImmediate(targetX);
        m_animW.setImmediate(targetW);
    } else {
        if (!wasVisible) {
            float seedW = std::min(targetW, 54.f);
            m_animW.setImmediate(seedW);
            m_animX.setImmediate((screenWidth - seedW) * 0.5f);
        }
        m_animX.set(targetX, 0.22f, nxui::Easing::outCubic);
        m_animW.set(targetW, 0.22f, nxui::Easing::outCubic);
        m_textReveal.setImmediate(0.32f);
        m_textReveal.set(1.f, 0.18f, nxui::Easing::outCubic);
    }

    m_rect.x = m_animX.value();
    m_rect.width = m_animW.value();
}

void TitlePillWidget::setGameInfo(const std::string& title, const std::string& playtime,
                                 float screenWidth) {
    if (screenWidth < 0.f) screenWidth = m_canvasWidth;
    if (title.empty() || playtime.empty()) {
        setText(title, screenWidth);
        return;
    }
    const std::string layoutText = title + "   " + playtime;
    setText(layoutText, screenWidth);
    m_gameTitle = title;
    m_playtime = playtime;
    m_gameInfo = true;
}

void TitlePillWidget::hideAnimated(float screenWidth) {
    if (screenWidth < 0.f)
        screenWidth = m_canvasWidth;
    if (!isVisible() && !m_hideOnCollapse)
        return;

    if (!m_layoutInitialized) {
        setVisible(false);
        return;
    }

    const float seedW = std::max(0.f, m_animW.value());
    m_animW.set(seedW, 0.01f, nxui::Easing::outCubic);
    m_animX.set((screenWidth - seedW) * 0.5f, 0.01f, nxui::Easing::outCubic);
    m_animW.set(0.f, 0.18f, nxui::Easing::outCubic);
    m_animX.set(screenWidth * 0.5f, 0.18f, nxui::Easing::outCubic);
    m_textReveal.set(0.f, 0.12f, nxui::Easing::outCubic);
    m_hideOnCollapse = true;
    setVisible(true);
}

void TitlePillWidget::onContentUpdate(float dt) {
    (void)dt;

    if (m_layoutInitialized) {
        m_rect.x = m_animX.value();
        m_rect.width = m_animW.value();
        if (m_hideOnCollapse && m_animW.value() <= 0.5f) {
            m_hideOnCollapse = false;
            m_sourceText.clear();
            m_text.clear();
            setVisible(false);
        }
    }
}

void TitlePillWidget::onContentRender(nxui::Renderer& ren) {
    if (!m_font || m_text.empty()) return;

    nxui::Rect cr = contentRect();
    if (m_gameInfo) {
        constexpr float kGap = 18.f;
        constexpr float kBadgePadX = 12.f;
        const float statScale = 0.78f;
        const nxui::Vec2 statSize = m_font->measure(m_playtime);
        const float badgeW = statSize.x * statScale + kBadgePadX * 2.f;
        const float badgeH = std::max(25.f, cr.height * 0.68f);
        const float badgeX = cr.right() - badgeW;
        const float badgeY = cr.y + (cr.height - badgeH) * 0.5f;
        const float titleMax = std::max(24.f, badgeX - cr.x - kGap);
        const std::string title = ellipsize(m_font, m_gameTitle, titleMax);
        const nxui::Vec2 titleSize = m_font->measure(title);
        const float reveal = std::clamp(m_textReveal.value(), 0.f, 1.f);
        const float revealOffset = (1.f - reveal) * 3.f;
        const float titleY = cr.y + (cr.height - titleSize.y) * 0.5f + revealOffset;
        ren.pushClipRect(cr);
        ren.drawText(title, {cr.x, titleY}, m_font,
                     m_textColor.withAlpha(m_opacity * reveal), 1.f);
        ren.drawRoundedRect({badgeX, badgeY, badgeW, badgeH},
                            nxui::Color(1.f, 1.f, 1.f, 0.12f * m_opacity * reveal), badgeH * 0.5f);
        ren.drawRoundedRectOutline({badgeX, badgeY, badgeW, badgeH},
                                   nxui::Color(1.f, 1.f, 1.f, 0.20f * m_opacity * reveal),
                                   badgeH * 0.5f, 1.f);
        ren.drawText(m_playtime,
                     {badgeX + kBadgePadX, cr.y + (cr.height - statSize.y * statScale) * 0.5f + revealOffset},
                     m_font, m_textColor.withAlpha(0.82f * m_opacity * reveal), statScale);
        ren.popClipRect();
        return;
    }
    nxui::Vec2 textSz = m_font->measure(m_text);
    float tx = cr.x + (cr.width  - textSz.x) * 0.5f;
    float ty = cr.y + (cr.height - textSz.y) * 0.5f;
    float reveal = std::clamp(m_textReveal.value(), 0.f, 1.f);
    ren.pushClipRect(cr);
    ren.drawText(m_text, {tx, ty + (1.f - reveal) * 3.f}, m_font,
                 m_textColor.withAlpha(m_opacity * reveal), 1.f);
    ren.popClipRect();
}

nxui::Vec2 TitlePillWidget::computeContentSize() const {
    if (!m_font || m_text.empty()) return {0.f, 0.f};
    return m_font->measure(m_text);
}
