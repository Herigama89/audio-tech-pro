#pragma once

#include <JuceHeader.h>
#include "ToolIcons.h"
#include "Theme.h"

namespace riff
{
/**
    The Slate skin's panel down the right of the tracks area: "Editor", the tools as a list (the one in use lit), and
    "Media", keys that open the Browser, the Loop Browser and the Library. View > Tool Panel shows or hides it.
*/
class ToolPanel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    using Tool = TimelineState::Tool;
    static constexpr int preferredWidth = 124;

    std::function<void (Tool)> onTool;
    std::function<Tool()> currentTool;
    std::function<void (int which)> onMedia;   // 0 Browser, 1 Loops, 2 Library
    std::function<void()> onClose;

    void refresh() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        g.setColour (theme::stripEdge);
        g.drawVerticalLine (0, 0.0f, (float) getHeight());
        auto area = getLocalBounds();
        paintTitle (g, area.removeFromTop (titleHeight), "Editor");
        const auto now = currentTool ? currentTool() : Tool::pointer;
        for (const auto tool : tools())
        {
            const auto row = area.removeFromTop (rowHeight).reduced (4, 1);
            if (tool == now)
            {
                g.setColour (theme::panel.brighter (0.16f));
                g.fillRoundedRectangle (row.toFloat(), 3.0f);
                g.setColour (theme::accent);
                g.fillRect (row.withWidth (2).reduced (0, 4));
            }
            toolicons::draw (g, tool, row.withWidth (row.getHeight()).reduced (5).translated (6, 0).toFloat(), tool == now ? theme::text : theme::text.withAlpha (0.8f));
            g.setColour (tool == now ? theme::text : theme::text.withAlpha (0.85f));
            g.setFont (juce::FontOptions (12.5f));
            g.drawText (toolicons::name (tool), row.withTrimmedLeft (row.getHeight() + 10), juce::Justification::centredLeft, true);
        }
        area.removeFromTop (8);
        mediaTop = area.getY();
        paintTitle (g, area.removeFromTop (titleHeight), "Media");
        const char* media[] { "Browser", "Loops", "Library" };
        for (int i = 0; i < 3; ++i)
        {
            const auto row = area.removeFromTop (rowHeight).reduced (4, 1);
            g.setColour (theme::text.withAlpha (0.55f));
            g.drawText (juce::CharPointer_UTF8 ("\xe2\x96\xb8"), row.withWidth (14).translated (6, 0), juce::Justification::centred);
            const auto folder = row.withTrimmedLeft (22).withWidth (14).withSizeKeepingCentre (13, 9).toFloat();
            g.setColour (theme::text.withAlpha (0.75f));
            g.fillRoundedRectangle (folder, 1.5f);
            g.setColour (theme::text.withAlpha (0.9f));
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (media[i], row.withTrimmedLeft (42), juce::Justification::centredLeft, true);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto y = e.getPosition().y;
        if (y < titleHeight && e.x > getWidth() - 22)
        {
            if (onClose) onClose();
            return;
        }
        const auto toolIndex = (y - titleHeight) / rowHeight;
        if (y >= titleHeight && toolIndex < (int) tools().size())
        {
            if (onTool) onTool (tools()[(size_t) toolIndex]);
            repaint();
            return;
        }
        const auto mediaIndex = (y - mediaTop - titleHeight) / rowHeight;
        if (y >= mediaTop + titleHeight && mediaIndex >= 0 && mediaIndex < 3 && onMedia)
            onMedia (mediaIndex);
    }

private:
    static constexpr int titleHeight = 22, rowHeight = 28;
    int mediaTop = 0;

    static const std::vector<Tool>& tools()
    {
        static const std::vector<Tool> list { Tool::pointer, Tool::marquee, Tool::scissors, Tool::pencil, Tool::fade, Tool::glue, Tool::eraser, Tool::zoom };
        return list;
    }

    void paintTitle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
    {
        g.setColour (theme::toolbar);
        g.fillRect (r);
        g.setColour (theme::stripEdge);
        g.drawHorizontalLine (r.getBottom() - 1, (float) r.getX(), (float) r.getRight());
        g.setColour (theme::text);
        g.setFont (juce::FontOptions (12.5f));
        g.drawText (text, r.reduced (8, 0), juce::Justification::centredLeft);
        g.setColour (theme::dimText);
        g.drawText (juce::CharPointer_UTF8 ("\xe2\x9c\x95"), r.removeFromRight (22), juce::Justification::centred);
    }
};
}
