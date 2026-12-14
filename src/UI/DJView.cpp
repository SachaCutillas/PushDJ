#include "DJView.h"
#include "StreamWindow.h"
#include "../Live/LiveKit.h"

namespace pushdj
{
    //==============================================================================
    // Couleurs
    //==============================================================================
    juce::Colour hotCueColour (int i)
    {
        static const juce::uint32 c[] = { 0xff28e214, 0xffff2a6d, 0xff21b4ff, 0xffff9a1f,
                                          0xfff5e50a, 0xffa35bff, 0xff14d6b0, 0xffff4fd8 };
        return juce::Colour (c[(size_t) (i & 7)]);
    }

    static juce::Colour deckColour (int i) { return i == 0 ? Theme::deckA : i == 1 ? Theme::deckB : juce::Colour (0xff35d0a0); }

    void waveLayers (int mode, float lo, float mid, float hi, float* h, juce::PixelARGB* c)
    {
        if (mode == 1)
        {
            // RGB : graves rouges, médiums verts, aigus bleus
            const float m = std::max ({ lo, mid, hi, 0.001f });
            const auto col = juce::Colour::fromFloatRGBA (lo / m, mid / m * 0.9f, hi / m, 1.0f);
            h[0] = m; h[1] = m * 0.55f; h[2] = 0;
            c[0] = col.getPixelARGB(); c[1] = col.brighter (0.6f).getPixelARGB(); c[2] = c[1];
        }
        else if (mode == 2)
        {
            // Bleu classique Rekordbox, cœur blanc pour les aigus
            const float m = std::max ({ lo, mid, hi });
            h[0] = m; h[1] = std::min (m, (mid + hi) * 0.6f); h[2] = std::min (m, hi * 0.7f);
            c[0] = juce::Colour (0xff1e5fd8).getPixelARGB();
            c[1] = juce::Colour (0xff5aa0ff).getPixelARGB();
            c[2] = juce::Colour (0xffdcebff).getPixelARGB();
        }
        else
        {
            // 3 bandes Rekordbox : graves bleus, médiums orange, aigus blancs (superposés)
            h[0] = lo; h[1] = mid; h[2] = hi;
            c[0] = juce::Colour (0xff1f63ff).getPixelARGB();
            c[1] = juce::Colour (0xffffa62b).getPixelARGB();
            c[2] = juce::Colour (0xfff4f4f4).getPixelARGB();
        }
    }

    void renderWave (juce::Image& img, int mode, const std::function<bool (int, float&, float&, float&)>& column)
    {
        const int w = img.getWidth(), h = img.getHeight();
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        const auto bg = juce::Colour (0xff0e1013).getPixelARGB();
        const int mid = h / 2;
        const float half = (float) (h / 2 - 1);
        for (int x = 0; x < w; ++x)
        {
            float lo = 0, md = 0, hi = 0;
            const bool has = column (x, lo, md, hi);
            float hh[3] {}; juce::PixelARGB cc[3];
            if (has) waveLayers (mode, lo, md, hi, hh, cc);
            int lim[3];
            for (int k = 0; k < 3; ++k) lim[k] = has ? (int) (juce::jlimit (0.0f, 1.0f, hh[k]) * half) : -1;
            for (int dy = 0; dy <= mid; ++dy)
            {
                juce::PixelARGB p = bg;
                if (dy <= lim[2]) p = cc[2];
                else if (dy <= lim[1]) p = cc[1];
                else if (dy <= lim[0]) p = cc[0];
                if (mid - dy >= 0) *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, mid - dy)) = p;
                if (dy > 0 && mid + dy < h) *reinterpret_cast<juce::PixelARGB*> (bd.getPixelPointer (x, mid + dy)) = p;
            }
        }
    }

    // max des 3 bandes sur [i0, i1)
    static bool bandMax (const Track& t, juce::int64 i0, juce::int64 i1, float& lo, float& mid, float& hi)
    {
        const auto n = (juce::int64) t.wavePoints();   // deck LIVE : seulement ce qui est déjà capturé
        i0 = std::max<juce::int64> (0, i0);
        i1 = std::min (n, std::max (i0 + 1, i1));
        if (i0 >= n || i1 <= 0) return false;
        int a = 0, b = 0, c = 0;
        for (auto i = i0; i < i1; ++i)
        {
            a = std::max (a, (int) t.wLow[(size_t) i]);
            b = std::max (b, (int) t.wMid[(size_t) i]);
            c = std::max (c, (int) t.wHigh[(size_t) i]);
        }
        lo = a / 255.0f; mid = b / 255.0f; hi = c / 255.0f;
        return true;
    }

    static void drawMarkerTriangle (juce::Graphics& g, float x, float y, float size, bool down, juce::Colour c)
    {
        juce::Path p;
        if (down) p.addTriangle (x - size, y, x + size, y, x, y + size * 1.3f);
        else p.addTriangle (x - size, y, x + size, y, x, y - size * 1.3f);
        g.setColour (c); g.fillPath (p);
    }

    //==============================================================================
    // Forme d'onde zoomée
    //==============================================================================
    WaveformZoom::WaveformZoom (Studio& s, int d) : studio (s), deck (s.dj.deck (d))
    {
        setOpaque (true);
        startTimerHz (60);
    }

    void WaveformZoom::paint (juce::Graphics& g)
    {
        const int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        auto t = deck.getTrack();
        const auto dc = deckColour (deck.index);
        if (t == nullptr || t->wLow.empty())
        {
            g.fillAll (juce::Colour (0xff0e1013));
            g.setColour (Theme::textDim); g.setFont (Theme::font (13.0f));
            g.drawText (studio.deckStatus[deck.index].isNotEmpty() ? studio.deckStatus[deck.index]
                                                                   : deck.index == DJEngine::prepDeck ? L ("Lecteur de preparation : bouton Ecouter", "Prep player: Listen button")
                                                                   : "Deck " + juce::String (deck.index == 0 ? "A" : "B") + L (" : glissez un morceau ou utilisez LOAD sur le DDJ-400", ": drag a track here or use LOAD on the DDJ-400"),
                        getLocalBounds(), juce::Justification::centred);
            g.setColour (dc); g.fillRect (0, 0, 4, h);
            return;
        }
        if (img.getWidth() != w || img.getHeight() != h) img = juce::Image (juce::Image::ARGB, w, h, false);

        const double pos = deck.targetSeconds();
        const double factor = deck.tempoFactor (studio.project.bpm.load());
        const double secPerPx = zoomSeconds * factor / w;
        const double hopsPerSec = t->sampleRate / Track::hop;
        const int cx = w / 2;
        renderWave (img, studio.waveColourMode, [&] (int x, float& lo, float& mid, float& hi)
        {
            const double s0 = pos + (x - cx) * secPerPx;
            if (s0 < 0) return false;
            return bandMax (*t, (juce::int64) (s0 * hopsPerSec), (juce::int64) ((s0 + secPerPx) * hopsPerSec), lo, mid, hi);
        });
        g.drawImageAt (img, 0, 0);

        auto toX = [&] (double sec) { return (float) (cx + (sec - pos) / secPerPx); };

        // boucle
        const double ls = deck.loopStart.load(), le = deck.loopEnd.load();
        if (ls >= 0 && le > ls)
        {
            const float x0 = toX (ls), x1 = toX (le);
            g.setColour (deck.loopActive ? juce::Colour (0x40ffb020) : juce::Colour (0x18ffffff));
            g.fillRect (x0, 0.0f, x1 - x0, (float) h);
            g.setColour (deck.loopActive ? juce::Colour (0xffffb020) : Theme::textDim);
            g.drawVerticalLine ((int) x0, 0, (float) h); g.drawVerticalLine ((int) x1, 0, (float) h);
        }

        // grille de temps
        if (t->bpm > 0)
        {
            const double bs = t->beatSeconds();
            const double sStart = pos - cx * secPerPx, sEnd = pos + (w - cx) * secPerPx;
            for (auto k = (juce::int64) std::ceil ((sStart - t->firstBeat) / bs); t->firstBeat + k * bs <= sEnd; ++k)
            {
                const float x = toX (t->firstBeat + k * bs);
                const bool bar = ((k % 4) + 4) % 4 == 0;
                g.setColour (bar ? juce::Colour (0x90ff3030) : juce::Colour (0x30ffffff));
                g.fillRect (x, 0.0f, bar ? 1.5f : 1.0f, (float) h);
                if (bar) { g.setColour (juce::Colour (0xffff3030)); g.fillRect (x - 2, 0.0f, 5.0f, 3.0f); }
            }
        }

        // cues mémoire (rouges), point de CUE (orange), hot cues (lettres colorées)
        for (auto m : deck.memoryCues) { const float x = toX (m); drawMarkerTriangle (g, x, 0, 6, true, Theme::red); }
        if (const double cp = deck.cuePoint.load(); cp >= 0)
        {
            const float x = toX (cp);
            g.setColour (juce::Colour (0xffff8c00)); g.drawVerticalLine ((int) x, 0, (float) h);
            drawMarkerTriangle (g, x, (float) h, 6, false, juce::Colour (0xffff8c00));
        }
        for (int i = 0; i < 8; ++i)
        {
            const double hc = deck.hotCues[(size_t) i].load();
            if (hc < 0) continue;
            const float x = toX (hc);
            if (x < -20 || x > w + 20) continue;
            const auto col = hotCueColour (i);
            g.setColour (col.withAlpha (0.8f)); g.drawVerticalLine ((int) x, 0, (float) h);
            auto box = juce::Rectangle<float> (x, 0, 14, 14);
            g.setColour (col); g.fillRoundedRectangle (box, 2);
            g.setColour (juce::Colours::black); g.setFont (Theme::font (11.0f, true));
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), box, juce::Justification::centred);
        }

        // deck LIVE : tête d'enregistrement (rien n'existe encore à droite)
        if (t->liveRecording.load())
        {
            const float rx = toX (t->lengthSeconds());
            if (rx < w)
            {
                g.setColour (juce::Colour (0x22e5484d)); g.fillRect (std::max (0.0f, rx), 0.0f, (float) w - std::max (0.0f, rx), (float) h);
                g.setColour (Theme::red); g.fillRect (rx - 1, 0.0f, 2.0f, (float) h);
                g.setFont (Theme::font (10.0f, true));
                g.drawText ("REC", (int) rx + 4, 2, 40, 12, juce::Justification::centredLeft);
            }
        }

        // tête de lecture
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRect (cx - 2, 0, 5, h);
        g.setColour (juce::Colours::white); g.fillRect (cx, 0, 1, h);

        // bouton TEMPS 1 ICI
        if (t->bpm > 0)
        {
            const auto br = downbeatButton().toFloat();
            const bool flash = juce::Time::getMillisecondCounter() - downbeatFlashMs < 700;
            g.setColour (flash ? juce::Colour (0xffff3030) : juce::Colour (0xd0181b20));
            g.fillRoundedRectangle (br, 4);
            g.setColour (juce::Colour (0xffff3030)); g.drawRoundedRectangle (br.reduced (0.5f), 4, 1.2f);
            g.setColour (flash ? juce::Colours::black : juce::Colours::white); g.setFont (Theme::font (11.0f, true));
            g.drawText (flash ? L ("GRILLE CALEE", "GRID SET") : L ("TEMPS 1 ICI", "BEAT 1 HERE"), br, juce::Justification::centred);
        }

        // étiquette du deck
        auto lab = juce::Rectangle<float> (4, (float) h - 20, deck.index == DJEngine::prepDeck ? 48.0f : 22.0f, 16);
        g.setColour (dc); g.fillRoundedRectangle (lab, 3);
        g.setColour (juce::Colours::black); g.setFont (Theme::font (12.0f, true));
        g.drawText (deck.index == 0 ? "A" : deck.index == 1 ? "B" : Lc ("PREPA", "PREP"), lab, juce::Justification::centred);
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f));
        g.drawText (juce::String (zoomSeconds, 0) + " s", w - 44, h - 16, 40, 14, juce::Justification::centredRight);
    }

    void WaveformZoom::mouseDown (const juce::MouseEvent& e)
    {
        onDownbeatBtn = false;
        if (auto t = deck.getTrack(); t != nullptr && t->bpm > 0 && downbeatButton().contains (e.getPosition()))
        {
            onDownbeatBtn = true;
            studio.deckSetDownbeatHere (deck.index);
            downbeatFlashMs = juce::Time::getMillisecondCounter();
            return;
        }
        lastDragX = e.x;
        wasPlaying = deck.playing;
        if (wasPlaying) deck.playPause();      // "toucher le disque"
    }

    void WaveformZoom::mouseDrag (const juce::MouseEvent& e)
    {
        if (onDownbeatBtn) return;
        auto t = deck.getTrack();
        if (t == nullptr || getWidth() <= 0) return;
        const double secPerPx = zoomSeconds * deck.tempoFactor (studio.project.bpm.load()) / getWidth();
        // depuis la position demandée (pas encore prise par le thread audio) : aucun mouvement perdu
        deck.seekSeconds (juce::jlimit (0.0, t->lengthSeconds(), deck.targetSeconds() - (e.x - lastDragX) * secPerPx));
        lastDragX = e.x;
        repaint();
    }

    void WaveformZoom::mouseUp (const juce::MouseEvent&)
    {
        if (onDownbeatBtn) { onDownbeatBtn = false; return; }
        if (wasPlaying && ! deck.playing) deck.playPause();
        wasPlaying = false;
    }

    void WaveformZoom::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        zoomSeconds = juce::jlimit (2.0f, 40.0f, zoomSeconds * (w.deltaY > 0 ? 1 / 1.15f : 1.15f));
    }

    //==============================================================================
    // Vue d'ensemble
    //==============================================================================
    WaveformOverview::WaveformOverview (Studio& s, int d) : studio (s), deck (s.dj.deck (d)) { startTimerHz (60); }

    void WaveformOverview::timerCallback()
    {
        if (! isShowing()) return;      // onglet caché : rien à faire
        auto t = deck.getTrack();
        const int x = t != nullptr ? (int) (deck.targetSeconds() / std::max (0.001, t->displaySeconds()) * getWidth()) : -1;
        // redessin dès que le curseur change de pixel, et au moins 4 fois par seconde (cues, boucles...)
        if (x != lastCursorX || juce::Time::getMillisecondCounter() - lastPaintMs > 250) repaint();
    }

    void WaveformOverview::rebuild (const Track& t)
    {
        const int w = getWidth(), h = getHeight();
        cache = juce::Image (juce::Image::ARGB, w, h, false);
        // deck LIVE : l'échelle couvre la durée annoncée (Spotify) ou un peu plus que ce qui est capturé
        const double hopsPerPx = (t.isLive() ? t.displaySeconds() * t.sampleRate / Track::hop : (double) t.wLow.size()) / std::max (1, w);
        renderWave (cache, studio.waveColourMode, [&] (int x, float& lo, float& mid, float& hi)
        {
            return bandMax (t, (juce::int64) (x * hopsPerPx), (juce::int64) ((x + 1) * hopsPerPx), lo, mid, hi);
        });
        cachedTrack = &t;
        cachedMode = studio.waveColourMode;
        cachedPoints = t.wavePoints();
        lastRebuildMs = juce::Time::getMillisecondCounter();
    }

    void WaveformOverview::paint (juce::Graphics& g)
    {
        const int w = getWidth(), h = getHeight();
        auto t = deck.getTrack();
        if (t == nullptr || t->wLow.empty() || w <= 0)
        {
            g.setColour (juce::Colour (0xff0e1013)); g.fillRect (getLocalBounds());
            return;
        }
        const bool liveGrew = t->isLive() && t->wavePoints() != cachedPoints && juce::Time::getMillisecondCounter() - lastRebuildMs > 250;
        if (cachedTrack != t.get() || cache.getWidth() != w || cache.getHeight() != h || cachedMode != studio.waveColourMode || liveGrew) rebuild (*t);
        g.drawImageAt (cache, 0, 0);

        const double len = std::max (0.001, t->displaySeconds());
        auto toX = [&] (double s) { return (float) (s / len * w); };
        const float px = toX (deck.targetSeconds());
        lastCursorX = (int) px; lastPaintMs = juce::Time::getMillisecondCounter();
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRect (0.0f, 0.0f, px, (float) h);                   // partie déjà jouée assombrie

        // minutes
        g.setColour (juce::Colour (0x30ffffff));
        for (int m = 1; m * 60 < len; ++m) g.drawVerticalLine ((int) toX (m * 60.0), (float) h - 4, (float) h);

        // phrases (Intro / Montée / Drop / Break / Outro)
        for (auto& ph : t->phrases)
        {
            g.setColour (phraseColour (ph.type));
            g.fillRect (toX (ph.start), 0.0f, std::max (1.0f, toX (ph.end) - toX (ph.start) - 1.0f), 3.0f);
        }

        const double ls = deck.loopStart.load(), le = deck.loopEnd.load();
        if (ls >= 0 && le > ls)
        {
            g.setColour (deck.loopActive ? juce::Colour (0x60ffb020) : juce::Colour (0x25ffffff));
            g.fillRect (toX (ls), 0.0f, std::max (2.0f, toX (le) - toX (ls)), (float) h);
        }
        for (auto m : deck.memoryCues) drawMarkerTriangle (g, toX (m), 0, 4, true, Theme::red);
        if (const double cp = deck.cuePoint.load(); cp >= 0) drawMarkerTriangle (g, toX (cp), 0, 4, true, juce::Colour (0xffff8c00));
        for (int i = 0; i < 8; ++i)
        {
            const double hc = deck.hotCues[(size_t) i].load();
            if (hc < 0) continue;
            auto box = juce::Rectangle<float> (toX (hc) - 5, (float) h - 11, 10, 11);
            g.setColour (hotCueColour (i)); g.fillRect (box);
            g.setColour (juce::Colours::black); g.setFont (Theme::font (9.0f, true));
            g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), box, juce::Justification::centred);
        }
        if (t->liveRecording.load())
        {
            const float rx = toX (t->lengthSeconds());
            g.setColour (juce::Colour (0x18e5484d)); g.fillRect (rx, 0.0f, (float) w - rx, (float) h);
            g.setColour (Theme::red); g.fillRect (rx - 1, 0.0f, 2.0f, (float) h);
        }
        g.setColour (juce::Colours::white); g.fillRect (px - 1, 0.0f, 2.0f, (float) h);
        g.setColour (Theme::outline); g.drawRect (getLocalBounds());
    }

    void WaveformOverview::mouseDown (const juce::MouseEvent& e)
    {
        if (auto t = deck.getTrack())
        {
            deck.seekSeconds (juce::jlimit (0.0, 1.0, e.x / (double) std::max (1, getWidth())) * t->displaySeconds());
            repaint();      // curseur tout de suite à l'endroit cliqué
        }
    }

    void WaveformOverview::mouseDrag (const juce::MouseEvent& e) { mouseDown (e); }

    //==============================================================================
    // Potard "vers l'autre deck"
    //==============================================================================
    TempoGlideBar::TempoGlideBar (Studio& s, int d) : studio (s), index (d)
    {
        setTooltip (L ("Glisser vers la droite : le deck ", "Drag right: deck ") + (d == 0 ? "A" : "B") + L (" monte (ou descend) progressivement au BPM du deck ", " glides up (or down) to the BPM of deck ")
                    + (d == 0 ? "B" : "A") + L (" (a gauche : BPM d'origine du morceau).\nDouble-clic = BPM de l'autre deck tout de suite ; clic droit = BPM d'origine ; molette ou SHIFT = reglage fin.",
                                                " (left: the track's original BPM).\nDouble-click = other deck's BPM at once; right-click = original BPM; wheel or SHIFT = fine adjust."));
    }

    juce::Rectangle<float> TempoGlideBar::track() const
    {
        auto r = getLocalBounds().toFloat();
        r.removeFromLeft (118); r.removeFromRight (64);
        return r.reduced (4, 0);
    }

    void TempoGlideBar::paint (juce::Graphics& g)
    {
        const auto dc = deckColour (index), oc = deckColour (1 - index);
        const juce::String od = index == 0 ? "B" : "A";
        const auto gl = studio.tempoGlide (index);
        const bool reached = gl.ok && (gl.same || gl.amount >= 0.9995);
        auto r = getLocalBounds().toFloat();
        g.setColour (Theme::panel); g.fillRoundedRectangle (r, 4);

        // étiquette : "A -> B  50 %"  puis le BPM actuel du deck
        auto lab = r.removeFromLeft (118).reduced (6, 0);
        auto name = lab.removeFromLeft (64);
        g.setColour (gl.ok ? Theme::text : Theme::textDim); g.setFont (Theme::font (12.0f, true));
        g.drawText ((index == 0 ? "A" : "B") + juce::String (juce::CharPointer_UTF8 (" \xe2\x86\x92 ")) + od, name, juce::Justification::centredLeft);
        if (gl.ok && ! gl.same)
        {
            g.setColour (reached ? Theme::green : Theme::textDim); g.setFont (Theme::font (10.5f, true));
            g.drawText (juce::String (juce::roundToInt (gl.amount * 100)) + "%", name, juce::Justification::centredRight);
        }
        g.setFont (Theme::font (12.5f, true)); g.setColour (dc);
        if (gl.ok) g.drawText (juce::String (gl.now, 2), lab, juce::Justification::centredRight);

        auto tr = track();
        const float cy = tr.getCentreY();
        auto right = r.removeFromRight (64).reduced (6, 0);
        if (! gl.ok)
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f));
            g.drawText (gl.why, tr, juce::Justification::centred);
            return;
        }
        // cible : BPM de l'autre deck (vert une fois atteint)
        g.setColour (reached ? Theme::green : oc); g.setFont (Theme::font (12.5f, true));
        g.drawText ((reached ? "= " : "") + juce::String (gl.to, 2), right, juce::Justification::centredLeft);

        // rail : BPM d'origine à gauche, BPM de l'autre deck à droite
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (tr.getX(), cy - 3, tr.getWidth(), 6, 3);
        if (gl.same)
        {
            g.setColour (Theme::green); g.setFont (Theme::font (11.0f, true));
            g.drawText (L ("deja au BPM de ", "already at the BPM of ") + od, tr, juce::Justification::centred);
            return;
        }
        const float x = tr.getX() + (float) gl.amount * tr.getWidth();
        juce::ColourGradient grad (dc, tr.getX(), cy, oc, tr.getRight(), cy, false);
        g.setGradientFill (grad); g.fillRoundedRectangle (tr.getX(), cy - 3, x - tr.getX(), 6, 3);
        g.setColour (reached ? Theme::green : juce::Colours::white);
        g.fillEllipse (x - 6, cy - 6, 12, 12);
    }

    void TempoGlideBar::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
        {
            studio.setTempoGlide (index, 0.0);   // retour au BPM d'origine
            repaint(); return;
        }
        dragStart = studio.tempoGlide (index).amount;
        dragging = true;
    }

    void TempoGlideBar::mouseDrag (const juce::MouseEvent& e)
    {
        if (! dragging) return;
        // relatif (pas de saut au clic) ; SHIFT = fin
        const float w = std::max (40.0f, track().getWidth());
        studio.setTempoGlide (index, dragStart + e.getDistanceFromDragStartX() / w * (e.mods.isShiftDown() ? 0.2 : 1.0));
        repaint();
    }

    void TempoGlideBar::mouseUp (const juce::MouseEvent&) { dragging = false; }

    void TempoGlideBar::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (! e.mods.isPopupMenu()) { studio.setTempoGlide (index, 1.0); repaint(); }
    }

    void TempoGlideBar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        const auto gl = studio.tempoGlide (index);
        if (! gl.ok || gl.same) return;
        studio.setTempoGlide (index, gl.amount + (w.deltaY + w.deltaX) * 0.05);
        repaint();
    }

    //==============================================================================
    // Deck
    //==============================================================================
    DeckPanel::DeckPanel (Studio& s, int d) : studio (s), index (d), deck (s.dj.deck (d)), overview (s, d), glide (s, d)
    {
        addAndMakeVisible (overview);
        addAndMakeVisible (glide);
        tempo.setSliderStyle (juce::Slider::LinearVertical);
        tempo.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        tempo.setRange (-1.0, 1.0);
        tempo.setDoubleClickReturnValue (true, 0.0);
        tempo.setColour (juce::Slider::thumbColourId, deckColour (d));
        tempo.setTooltip (L ("Tempo (double-clic = 0 %)", "Tempo (double-click = 0 %)"));
        // comme une platine Pioneer : vers le bas = plus rapide
        tempo.onValueChange = [this] { deck.tempoSlider = (float) -tempo.getValue(); };
        addAndMakeVisible (tempo);
    }

    void DeckPanel::refresh()
    {
        glide.repaint();
        if (! tempo.isMouseButtonDown())
            tempo.setValue (-deck.tempoSlider.load(), juce::dontSendNotification);
        tempo.setEnabled (! deck.syncOn);
        repaint();
    }

    void DeckPanel::resized()
    {
        auto r = getLocalBounds().reduced (6);
        header = r.removeFromTop (50);
        overview.setBounds (r.removeFromTop (42));
        r.removeFromTop (6);
        // même disposition pour A et B (pas de miroir) : tempo à gauche
        auto tcol = r.removeFromLeft (34);
        tempo.setBounds (tcol.withTrimmedBottom (16));
        r.removeFromLeft (4);
        buildControls();
    }

    juce::Rectangle<int> DeckPanel::followButtonRect() const
    {
        // en-tête : à droite de la ligne artiste / ENSUITE, avant le temps et le BPM
        auto h = getLocalBounds().reduced (6).removeFromTop (50);
        h.removeFromLeft (42);
        h.removeFromRight (104 + 110);
        return h.removeFromRight (70).removeFromBottom (20).reduced (2, 1);
    }

    void DeckPanel::buildControls()
    {
        ctls.clear();
        auto r = getLocalBounds().reduced (6);
        r.removeFromTop (50 + 42 + 6);
        r.removeFromLeft (38);

        // ---- APRES A / APRES B : "ce morceau peut suivre celui de l'autre deck" (enchaînement prévu, comme en Préparation)
        ctls.push_back ({ followButtonRect(),
                          [this] { return L ("APRES ", "AFTER ") + (index == 0 ? "B" : "A"); },
                          [this] { return studio.isFollowing (index); },
                          juce::Colour (0xff35d0a0),
                          [this] (auto&) { studio.toggleFollow (index); }, {} });

        // ---- jog + CUE / PLAY ----
        auto left = r.removeFromLeft (juce::jlimit (110, 160, r.getWidth() / 3));
        r.removeFromLeft (6);
        auto cuePlay = left.removeFromBottom (48);
        const int js = std::min (left.getWidth(), left.getHeight() - 4);
        jogRect = left.withSizeKeepingCentre (js, js);
        auto cueR = cuePlay.removeFromLeft (cuePlay.getWidth() / 2).withSizeKeepingCentre (46, 46);
        auto playR = cuePlay.withSizeKeepingCentre (46, 46);
        ctls.push_back ({ cueR, [] { return juce::String ("CUE"); }, [this] { return deck.hasTrack() && ! deck.playing; },
                          juce::Colour (0xffff8c00), [this] (auto&) { deck.cueDown(); }, [this] { deck.cueUp(); }, true });
        ctls.push_back ({ playR, [] { return juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 / \xe2\x9d\x9a\xe2\x9d\x9a")); }, [this] { return deck.playing.load(); },
                          Theme::green, [this] (auto&) { deck.playPause(); }, {}, true });

        const int rowH = juce::jlimit (18, 30, (r.getHeight() - 8 * 4) / 9);
        auto row = [&] { auto x = r.removeFromTop (rowH); r.removeFromTop (4); return x; };

        // ---- -> B / -> A : monter (ou descendre) progressivement au BPM de l'autre deck ----
        glide.setBounds (row());
        auto split = [] (juce::Rectangle<int> rr, int n, int i)
        {
            const int w = rr.getWidth() / n;
            return juce::Rectangle<int> (rr.getX() + i * w, rr.getY(), w - 3, rr.getHeight());
        };
        auto none = [] { return false; };
        auto txt = [] (const char* s) { return [s] { return juce::String (juce::CharPointer_UTF8 (s)); }; };

        // ---- SYNC / MASTER / Q / SLIP / MT / plage ----
        auto r1 = row();
        ctls.push_back ({ split (r1, 6, 0), txt ("SYNC"), [this] { return deck.syncOn.load(); }, Theme::blue,
                          [this] (auto&) { const double cb = studio.engine.getClockBeats(); deck.setSync (! deck.syncOn, cb - std::floor (cb)); }, {} });
        ctls.push_back ({ split (r1, 6, 1), txt ("MASTER"), [this] { return deck.isMaster.load(); }, Theme::accent,
                          [this] (auto&) { studio.deckToMaster (index); }, {} });
        ctls.push_back ({ split (r1, 6, 2), txt ("Q"), [this] { return deck.quantize.load(); }, juce::Colour (0xffe03030),
                          [this] (auto&) { deck.quantize = ! deck.quantize; }, {} });
        ctls.push_back ({ split (r1, 6, 3), txt ("SLIP"), [this] { return deck.slip.load(); }, juce::Colour (0xffff8c00),
                          [this] (auto&) { deck.slip = ! deck.slip; }, {} });
        ctls.push_back ({ split (r1, 6, 4), txt ("MT"), [this] { return deck.keyLock.load(); }, juce::Colour (0xff5c9dff),
                          [this] (auto&) { deck.keyLock = ! deck.keyLock; studio.status (deck.keyLock ? L ("MASTER TEMPO : la tonalite ne bouge plus avec le tempo", "MASTER TEMPO: the key no longer follows the tempo") : L ("MASTER TEMPO off (vinyle)", "MASTER TEMPO off (vinyl)")); }, {} });
        ctls.push_back ({ split (r1, 6, 5), [this] { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (juce::roundToInt (deck.tempoRange.load() * 100)) + "%"; },
                          none, Theme::textDim,
                          [this] (auto&)
                          {
                              static const float ranges[] = { 0.06f, 0.08f, 0.10f, 0.16f, 0.25f, 0.5f };
                              int cur = 0;
                              for (int k = 0; k < 6; ++k) if (std::abs (ranges[k] - deck.tempoRange.load()) < 0.001f) cur = k;
                              deck.tempoRange = ranges[(cur + 1) % 6];
                          }, {} });

        // ---- Tonalité : KEY - / KEY / KEY + / KEY SYNC / REV / VINYL ----
        auto r2 = row();
        ctls.push_back ({ split (r2, 6, 0), txt ("KEY -"), none, juce::Colour (0xff35d0a0),
                          [this] (auto&) { deck.keyShift = juce::jlimit (-12, 12, deck.keyShift.load() - 1); }, {} });
        ctls.push_back ({ split (r2, 6, 1),
                          [this]
                          {
                              const int k = deck.effectiveKey (studio.project.bpm.load());
                              const int s = deck.keyShift.load();
                              return (k >= 0 ? Keys::camelot (k) : juce::String ("--")) + (s != 0 ? (s > 0 ? " +" : " ") + juce::String (s) : juce::String());
                          },
                          [this] { return deck.keyShift.load() != 0; }, juce::Colour (0xff35d0a0),
                          [this] (auto&) { deck.keyShift = 0; }, {} });
        ctls.push_back ({ split (r2, 6, 2), txt ("KEY +"), none, juce::Colour (0xff35d0a0),
                          [this] (auto&) { deck.keyShift = juce::jlimit (-12, 12, deck.keyShift.load() + 1); }, {} });
        ctls.push_back ({ split (r2, 6, 3), txt ("KEY SYNC"), none, juce::Colour (0xff35d0a0),
                          [this] (auto&) { studio.deckKeySync (index); }, {} });
        ctls.push_back ({ split (r2, 6, 4), txt ("REV"), [this] { return deck.reverse.load(); }, juce::Colour (0xffd04de0),
                          [this] (auto&) { studio.deckCensor (index, true); }, [this] { studio.deckCensor (index, false); } });
        ctls.push_back ({ split (r2, 6, 5), txt ("VINYL"), [this] { return deck.vinylMode.load(); }, Theme::textDim,
                          [this] (auto&) { deck.vinylMode = ! deck.vinylMode; }, {} });

        // ---- Modes de pads (comme les 8 modes du DDJ-400 / Rekordbox) ----
        static const char* modeShort[] = { "CUE", "KEYS", "LOOP", "FX1", "JUMP", "FX2", "SMPL", "KEY" };
        static const int modeOrder[] = { 0, 1, 2, 4, 3, 5, 6, 7 };
        auto r3 = row();
        for (int k = 0; k < 8; ++k)
        {
            const int m = modeOrder[k];
            ctls.push_back ({ split (r3, 8, k), [m] { return juce::String (modeShort[m]); }, [this, m] { return deck.padMode.load() == m; },
                              juce::Colour (0xffc8ccd0), [this, m] (auto&) { studio.setPadMode (index, m); }, {} });
        }

        // ---- 8 pads de performance ----
        for (int line = 0; line < 2; ++line)
        {
            auto rr = row();
            for (int k = 0; k < 4; ++k)
            {
                const int p = line * 4 + k;
                ctls.push_back ({ split (rr, 4, k),
                                  [this, p]
                                  {
                                      const int m = deck.padMode.load();
                                      auto l = studio.padLabel (index, m, p);
                                      if (m == (int) PadMode::HotCue && deck.hotCues[(size_t) p].load() >= 0) l << "  " << formatTime (deck.hotCues[(size_t) p].load());
                                      return l;
                                  },
                                  [this, p]
                                  {
                                      const int m = deck.padMode.load();
                                      return studio.padActive (index, m, p) || (m == (int) PadMode::HotCue && deck.hotCues[(size_t) p].load() >= 0);
                                  },
                                  juce::Colour (0xff808890),
                                  [this, p] (const juce::MouseEvent& e)
                                  {
                                      padPressMode[p] = deck.padMode.load();
                                      studio.djPad (index, padPressMode[p], p, true, e.mods.isPopupMenu() || e.mods.isShiftDown());
                                  },
                                  [this, p] { if (padPressMode[p] >= 0) studio.djPad (index, padPressMode[p], p, false, false); padPressMode[p] = -1; } });
                ctls.back().dynColour = [this, p]
                {
                    const auto c = studio.padColour (index, deck.padMode.load(), p);
                    return c.isTransparent() ? Theme::textDim : c;
                };
            }
        }

        // ---- Boucles ----
        auto r5 = row();
        const auto lc = juce::Colour (0xffffb020);
        ctls.push_back ({ split (r5, 7, 0), txt ("IN"), none, lc, [this] (auto&) { deck.loopIn(); }, {} });
        ctls.push_back ({ split (r5, 7, 1), txt ("OUT"), none, lc, [this] (auto&) { deck.loopOut(); }, {} });
        ctls.push_back ({ split (r5, 7, 2), txt ("RELOOP"), [this] { return deck.loopActive.load(); }, lc, [this] (auto&) { deck.reloopExit(); }, {} });
        ctls.push_back ({ split (r5, 7, 3), txt (Lc ("4 T", "4 BEAT")), none, lc, [this] (auto&) { deck.beatLoop (4); }, {} });
        ctls.push_back ({ split (r5, 7, 4), txt ("1/2X"), none, lc, [this] (auto&) { deck.scaleLoop (0.5); }, {} });
        ctls.push_back ({ split (r5, 7, 5), txt ("2X"), none, lc, [this] (auto&) { deck.scaleLoop (2.0); }, {} });
        ctls.push_back ({ split (r5, 7, 6), txt ("CAPTURE"), none, juce::Colour (0xffe05090),
                          [this] (auto&) { studio.captureDeckLoop (index); }, {} });

        // ---- Beat jump + memory cues ----
        auto r6 = row();
        ctls.push_back ({ split (r6, 7, 0), txt ("\xe2\x97\x80\xe2\x97\x80"), none, Theme::blue,
                          [this] (auto&) { deck.beatJump (-jumpSize); }, {} });
        ctls.push_back ({ split (r6, 7, 1), [this] { return juce::String (jumpSize) + L (" T", " BEAT"); }, none, Theme::blue,
                          [this] (const juce::MouseEvent& e)
                          {
                              jumpSize = e.mods.isPopupMenu() ? std::max (1, jumpSize / 2) : (jumpSize >= 64 ? 1 : jumpSize * 2);
                          }, {} });
        ctls.push_back ({ split (r6, 7, 2), txt ("\xe2\x96\xb6\xe2\x96\xb6"), none, Theme::blue,
                          [this] (auto&) { deck.beatJump (jumpSize); }, {} });
        ctls.push_back ({ split (r6, 7, 3), txt ("MEMORY"), none, Theme::red,
                          [this] (auto&) { deck.addMemoryCue(); studio.status (L ("Memory cue ajoute", "Memory cue added")); }, {} });
        ctls.push_back ({ split (r6, 7, 4), txt ("\xe2\x97\x80 CALL"), none, Theme::red,
                          [this] (auto&) { deck.callCue (false); }, {} });
        ctls.push_back ({ split (r6, 7, 5), txt ("CALL \xe2\x96\xb6"), none, Theme::red,
                          [this] (auto&) { deck.callCue (true); }, {} });
        ctls.push_back ({ split (r6, 7, 6), txt ("DELETE"), none, Theme::red,
                          [this] (auto&) { deck.deleteMemoryCue(); }, {} });

        // ---- STEMS (morceau préparé en LIVE) : ON / OFF de chaque stem, clic droit = SOLO ; même état que la page STEMS du Push ----
        auto r7 = row();
        for (int k = 0; k < live::numStems; ++k)
            ctls.push_back ({ split (r7, 5, k), [k] { return live::stemName (k); },
                              [this, k] { return deck.hasStems() && deck.stemOn[(size_t) k].load(); }, live::stemColour (k),
                              [this, k] (const juce::MouseEvent& e)
                              {
                                  if (! deck.hasStems())
                                  {
                                      studio.status (L ("STEMS : ce morceau n'est pas prepare (onglet Preparation, cadre LIVE : Preparer LIVE)", "STEMS: this track isn't prepared (Prep tab, LIVE box: Prepare LIVE)"));
                                      return;
                                  }
                                  if (e.mods.isPopupMenu())
                                  {
                                      bool solo = true;
                                      for (int s = 0; s < live::numStems; ++s) solo &= deck.stemOn[(size_t) s].load() == (s == k);
                                      for (int s = 0; s < live::numStems; ++s) deck.stemOn[(size_t) s] = solo || s == k;
                                  }
                                  else deck.stemOn[(size_t) k] = ! deck.stemOn[(size_t) k].load();
                              }, {} });
        ctls.push_back ({ split (r7, 5, 4), [this] { return deck.hasStems() ? L ("TOUS", "ALL") : juce::String ("STEMS -"); },
                          [this] { bool all = deck.hasStems(); for (auto& o : deck.stemOn) all &= o.load(); return all; }, Theme::textDim,
                          [this] (auto&) { for (auto& o : deck.stemOn) o = true; }, {} });
    }

    void DeckPanel::paint (juce::Graphics& g)
    {
        const auto dc = deckColour (index);
        g.setColour (Theme::bgDarker); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 5);
        if (dropHover) { g.setColour (dc); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2), 5, 2); }

        auto t = deck.getTrack();
        const double dawBpm = studio.project.bpm.load();

        // ---- en-tête ----
        auto h = header;
        auto num = h.removeFromLeft (34).withSizeKeepingCentre (30, 40);
        g.setColour (dc); g.fillRoundedRectangle (num.toFloat(), 4);
        g.setColour (juce::Colours::black); g.setFont (Theme::font (22.0f, true));
        g.drawText (index == 0 ? "A" : "B", num, juce::Justification::centred);
        h.removeFromLeft (8);

        auto bpmR = h.removeFromRight (104);
        auto timeR = h.removeFromRight (110);
        if (t != nullptr)
        {
            auto titleR = h.removeFromTop (24);
            if (t->isLive())
            {
                // pastille LIVE (rouge pendant la capture)
                auto badge = titleR.removeFromLeft (40).withTrimmedTop (6).withTrimmedBottom (1).toFloat();
                const bool rec = t->liveRecording.load();
                g.setColour (rec ? Theme::red : Theme::panelLight); g.fillRoundedRectangle (badge, 3);
                g.setColour (rec ? juce::Colours::white : Theme::text); g.setFont (Theme::font (10.5f, true));
                g.drawText ("LIVE", badge, juce::Justification::centred);
                titleR.removeFromLeft (6);
            }
            g.setColour (Theme::text); g.setFont (Theme::font (15.0f, true));
            g.drawText (t->title, titleR, juce::Justification::bottomLeft, true);
            h.removeFromRight (76);       // bouton APRES A / B
            const auto planned = studio.plannedNextText (t->file, 3);
            g.setColour (Theme::textDim); g.setFont (Theme::font (12.5f));
            g.drawText (t->artist, planned.isEmpty() ? h : h.withHeight (14), juce::Justification::topLeft, true);
            if (planned.isNotEmpty())
            {
                // enchaînements prévus en préparation après ce morceau
                auto pr = h.withTrimmedTop (14);
                g.setColour (juce::Colour (0xff35d0a0)); g.setFont (Theme::font (11.0f, true));
                g.drawText (L ("ENSUITE :", "NEXT:"), pr.removeFromLeft (62), juce::Justification::centredLeft);
                g.drawText (planned, pr, juce::Justification::centredLeft, true);
            }

            const double p = deck.positionSeconds(), len = t->lengthSeconds();
            if (t->liveRecording.load())
            {
                // Deck LIVE : avance = audio déjà capturé devant la tête de lecture
                const double margin = deck.liveMarginSeconds();
                const double tf = deck.tempoFactor (dawBpm);
                const bool starved = deck.starved.load();
                g.setColour (starved ? Theme::red : margin < 8.0 ? Theme::accent : Theme::green);
                g.setFont (Theme::font (19.0f, true));
                g.drawText (starved ? L ("ATTENTE", "WAITING") : "+" + juce::String (margin, 1) + " s", timeR.removeFromTop (26), juce::Justification::centredRight);
                g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f));
                juce::String sub = "REC " + formatTime (len);
                if (deck.playing.load() && tf > 1.0005 && ! starved) sub << L ("  vide ", "  empty in ") << formatTime (margin / (tf - 1.0));
                g.drawText (sub, timeR, juce::Justification::topRight);
            }
            else
            {
                g.setColour (Theme::text); g.setFont (Theme::font (19.0f, true));
                g.drawText ("-" + formatTime (len - p), timeR.removeFromTop (26), juce::Justification::centredRight);
                g.setColour (Theme::textDim); g.setFont (Theme::font (12.0f));
                g.drawText (formatTime (p), timeR, juce::Justification::topRight);
            }

            const double eb = deck.effectiveBpm (dawBpm);
            g.setColour (deck.syncOn ? Theme::blue : Theme::text); g.setFont (Theme::font (24.0f, true));
            g.drawText (t->bpm > 0 ? juce::String (eb, 2) : "--.--", bpmR.removeFromTop (28), juce::Justification::centredRight);
            const double pct = (deck.tempoFactor (dawBpm) - 1.0) * 100.0;
            g.setColour (std::abs (pct) < 0.005 ? Theme::textDim : Theme::accent); g.setFont (Theme::font (12.0f, true));
            g.drawText ((pct >= 0 ? "+" : "") + juce::String (pct, 2) + "%   " + juce::String (t->bpm, 1), bpmR, juce::Justification::topRight);
        }
        else
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (14.0f));
            g.drawText (studio.deckStatus[index].isNotEmpty() ? studio.deckStatus[index] : L ("Aucun morceau charge", "No track loaded"), h, juce::Justification::centredLeft);
        }

        // plage de tempo sous le slider
        auto tb = tempo.getBounds();
        g.setColour (Theme::textDim); g.setFont (Theme::font (10.0f, true));
        g.drawText (deck.syncOn ? "SYNC" : "TEMPO", tb.getX() - 4, tb.getBottom() + 2, tb.getWidth() + 8, 12, juce::Justification::centred);

        // ---- jog ----
        auto jr = jogRect.toFloat().reduced (2);
        g.setColour (juce::Colour (0xff16181b)); g.fillEllipse (jr);
        g.setColour (deck.playing ? dc : Theme::panelLight); g.drawEllipse (jr, 3);
        g.setColour (Theme::panel); g.fillEllipse (jr.reduced (jr.getWidth() * 0.22f));
        if (t != nullptr)
        {
            const float ang = (float) (deck.positionSeconds() / 1.8 * juce::MathConstants<double>::twoPi);
            const auto c = jr.getCentre();
            const float rad = jr.getWidth() * 0.5f - 7;
            g.setColour (juce::Colours::white);
            g.drawLine (c.x + std::sin (ang) * rad * 0.62f, c.y - std::cos (ang) * rad * 0.62f, c.x + std::sin (ang) * rad, c.y - std::cos (ang) * rad, 3);
            // compteur de temps dans la mesure
            if (t->bpm > 0)
            {
                const double beats = (deck.positionSeconds() - t->firstBeat) / t->beatSeconds();
                const int bi = (((int) std::floor (beats)) % 4 + 4) % 4;
                for (int k = 0; k < 4; ++k)
                {
                    auto dot = juce::Rectangle<float> (c.x - 22 + k * 12, c.y - 4, 8, 8);
                    g.setColour (k == bi ? (k == 0 ? Theme::red : dc) : Theme::panelLight);
                    g.fillEllipse (dot);
                }
            }
        }
        g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
        g.drawText (deck.vinylMode ? "VINYL" : "CDJ", jogRect.withTrimmedTop (jogRect.getHeight() * 2 / 3), juce::Justification::centred);

        // ---- boutons ----
        for (size_t i = 0; i < ctls.size(); ++i)
        {
            auto c = ctls[i];
            if (c.dynColour) c.colour = c.dynColour();
            const bool lit = c.lit && c.lit();
            auto rf = c.r.toFloat();
            if (c.round)
            {
                g.setColour (lit ? c.colour : Theme::panel); g.fillEllipse (rf);
                g.setColour (c.colour.withAlpha (lit ? 1.0f : 0.7f)); g.drawEllipse (rf.reduced (1), 2);
            }
            else
            {
                g.setColour (lit ? c.colour : Theme::panel); g.fillRoundedRectangle (rf, 3);
                g.setColour (c.colour.withAlpha (lit ? 1.0f : 0.35f)); g.drawRoundedRectangle (rf.reduced (0.5f), 3, 1);
            }
            if ((int) i == pressed) { g.setColour (juce::Colours::white.withAlpha (0.2f)); g.fillRoundedRectangle (rf, 3); }
            g.setColour (lit ? juce::Colours::black : (c.round ? c.colour : Theme::text));
            g.setFont (Theme::font (c.round ? 12.0f : 11.0f, true));
            g.drawFittedText (c.label ? c.label() : juce::String(), c.r.reduced (2, 0), juce::Justification::centred, 1, 0.7f);
        }
    }

    void DeckPanel::mouseDown (const juce::MouseEvent& e)
    {
        for (size_t i = 0; i < ctls.size(); ++i)
            if (ctls[i].r.contains (e.getPosition()))
            {
                pressed = (int) i;
                if (ctls[i].down) ctls[i].down (e);
                studio.changed();
                repaint();
                return;
            }
        if (jogRect.contains (e.getPosition()))
        {
            jogDragging = true;
            jogLast = e.position;
            deck.jogTouch (true);
        }
    }

    void DeckPanel::mouseDrag (const juce::MouseEvent& e)
    {
        if (! jogDragging) return;
        const auto c = jogRect.toFloat().getCentre();
        const float a0 = std::atan2 (jogLast.y - c.y, jogLast.x - c.x);
        const float a1 = std::atan2 (e.position.y - c.y, e.position.x - c.x);
        float d = a1 - a0;
        if (d > juce::MathConstants<float>::pi) d -= juce::MathConstants<float>::twoPi;
        if (d < -juce::MathConstants<float>::pi) d += juce::MathConstants<float>::twoPi;
        const int ticks = juce::roundToInt (d / juce::MathConstants<float>::twoPi * 720.0f);
        if (ticks != 0) { deck.jogTurn (ticks, true); jogLast = e.position; }
    }

    void DeckPanel::mouseUp (const juce::MouseEvent&)
    {
        if (juce::isPositiveAndBelow (pressed, (int) ctls.size()) && ctls[(size_t) pressed].up) ctls[(size_t) pressed].up();
        pressed = -1;
        if (jogDragging) { jogDragging = false; deck.jogTouch (false); }
        repaint();
    }

    void DeckPanel::itemDropped (const SourceDetails& d)
    {
        dropHover = false;
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (p.isFile) studio.loadDeck (index, p.file);
        repaint();
    }

    void DeckPanel::filesDropped (const juce::StringArray& files, int, int)
    {
        dropHover = false;
        if (! files.isEmpty()) studio.loadDeck (index, juce::File (files[0]));
        repaint();
    }

    //==============================================================================
    // Mixer DJ
    //==============================================================================
    void DJMixerPanel::setupKnob (juce::Slider& s, double mn, double mx, double def, const juce::String& tip)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (mn, mx);
        s.setValue (def, juce::dontSendNotification);
        s.setDoubleClickReturnValue (true, def);
        s.setPopupDisplayEnabled (true, true, this);
        s.setTooltip (tip);
        addAndMakeVisible (s);
    }

    DJMixerPanel::DJMixerPanel (Studio& s) : studio (s)
    {
        for (int d = 0; d < 2; ++d)
        {
            auto& st = strip[d];
            auto& deck = studio.dj.deck (d);
            setupKnob (st.trim, -12, 12, 0, "TRIM (dB)");
            setupKnob (st.hi, DJEngine::eqMinDb, DJEngine::eqMaxDb, 0, L ("EQ HI (dB, -40 = coupe)", "EQ HI (dB, -40 = kill)"));
            setupKnob (st.mid, DJEngine::eqMinDb, DJEngine::eqMaxDb, 0, "EQ MID (dB)");
            setupKnob (st.low, DJEngine::eqMinDb, DJEngine::eqMaxDb, 0, "EQ LOW (dB)");
            for (auto* k : { &st.hi, &st.mid, &st.low }) k->setSkewFactorFromMidPoint (0.0);   // 0 dB au milieu de la course
            setupKnob (st.filter, -1, 1, 0, L ("FILTER (gauche = passe-bas, droite = passe-haut)", "FILTER (left = low-pass, right = high-pass)"));
            for (auto* k : { &st.trim, &st.hi, &st.mid, &st.low, &st.filter }) k->setColour (juce::Slider::rotarySliderFillColourId, deckColour (d));
            st.trim.onValueChange = [&st, &deck] { deck.trim = (float) st.trim.getValue(); };
            st.hi.onValueChange = [&st, &deck] { deck.eqHi = (float) st.hi.getValue(); };
            st.mid.onValueChange = [&st, &deck] { deck.eqMid = (float) st.mid.getValue(); };
            st.low.onValueChange = [&st, &deck] { deck.eqLow = (float) st.low.getValue(); };
            st.filter.onValueChange = [&st, &deck] { deck.filter = (float) st.filter.getValue(); };
            st.fader.setSliderStyle (juce::Slider::LinearVertical);
            st.fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            st.fader.setRange (0, 1);
            st.fader.setDoubleClickReturnValue (true, 1.0);
            st.fader.setColour (juce::Slider::thumbColourId, deckColour (d));
            st.fader.onValueChange = [&st, &deck] { deck.fader = (float) st.fader.getValue(); };
            addAndMakeVisible (st.fader);
            st.cue.setClickingTogglesState (false);
            st.cue.setTooltip (L ("CASQUE : le deck part au casque SEULEMENT (il quitte la salle). Re-clic : il revient en salle.\n"
                                  "Seul deck qui joue en salle : il y reste (la musique ne se coupe pas).",
                                  "CUE: the deck goes to the headphones ONLY (it leaves the room). Click again: back to the room.\n"
                                  "If it's the only deck playing in the room, it stays there (the music doesn't stop)."));
            st.cue.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff8c00));
            st.cue.onClick = [this, d] { studio.toggleDeckCue (d); };
            addAndMakeVisible (st.cue);
        }
        xfader.setSliderStyle (juce::Slider::LinearHorizontal);
        xfader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        xfader.setRange (-1, 1);
        xfader.setDoubleClickReturnValue (true, 0);
        xfader.onValueChange = [this] { studio.dj.crossfader = (float) xfader.getValue(); };
        addAndMakeVisible (xfader);

        setupKnob (hpLevel, 0, 1, 0.8, L ("Niveau casque", "Headphones level"));
        setupKnob (hpMix, 0, 1, 0, L ("Mix casque : CUE <-> MASTER", "Headphones mix: CUE <-> MASTER"));
        hpLevel.onValueChange = [this] { studio.dj.headphoneLevel = (float) hpLevel.getValue(); };
        hpMix.onValueChange = [this] { studio.dj.headphoneMix = (float) hpMix.getValue(); };

        for (int k = 0; k < (int) BeatFxType::NumTypes; ++k) fxType.addItem (beatFxName ((BeatFxType) k), k + 1);
        fxType.onChange = [this] { studio.dj.fxType = fxType.getSelectedItemIndex(); };
        fxTarget.addItemList ({ "Deck A", "Deck B", Lc ("Master (tout)", "Master (all)"), "A + B" }, 1);
        fxTarget.onChange = [this] { studio.dj.fxTarget = fxTarget.getSelectedItemIndex(); studio.touchDeck (fxTarget.getSelectedItemIndex()); };
        setupKnob (fxLevel, 0, 1, 0.5, L ("BEAT FX : niveau / profondeur", "BEAT FX: level / depth"));
        fxLevel.onValueChange = [this] { studio.dj.fxLevel = (float) fxLevel.getValue(); };
        fxOn.onClick = [this] { studio.dj.fxOn = ! studio.dj.fxOn; };
        fxOn.setColour (juce::TextButton::buttonOnColourId, Theme::red);
        beatDown.onClick = [this] { studio.dj.fxBeatIndex = std::max (0, studio.dj.fxBeatIndex - 1); };
        beatUp.onClick = [this] { studio.dj.fxBeatIndex = std::min (DJEngine::numFxBeats - 1, studio.dj.fxBeatIndex + 1); };
        dawSide.addItemList ({ "THRU", "A", "B" }, 1);
        dawSide.setTooltip (L ("Affectation de la sortie du DAW au crossfader", "Crossfader assign of the DAW output"));
        dawSide.onChange = [this] { studio.dj.dawCrossfaderSide = dawSide.getSelectedItemIndex(); };
        for (int k = 0; k < (int) ColorFxType::NumTypes; ++k) cfxType.addItem (colorFxName ((ColorFxType) k), k + 1);
        cfxType.setTooltip (L ("SOUND COLOR FX : effet des boutons FILTER des voies", "SOUND COLOR FX: effect of the channel FILTER knobs"));
        cfxType.onChange = [this] { studio.dj.colorFx = cfxType.getSelectedItemIndex(); };
        recBtn.setTooltip (L ("Enregistre le mix (WAV 24 bits + liste des morceaux) dans Musique/PushDJ Recordings", "Records the mix (24-bit WAV + track list) to Music/PushDJ Recordings"));
        recBtn.setColour (juce::TextButton::buttonOnColourId, Theme::red);
        recBtn.onClick = [this] { studio.toggleMixRecording(); };
        auxBtn.setTooltip (L ("Entree ligne (OP-1, synthe...) dans le mix. Clic droit : reglages, capture, horloge MIDI", "Line input (OP-1, synth...) into the mix. Right-click: settings, capture, MIDI clock"));
        auxBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff8c00));
        auxBtn.onClick = [this]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu()) return;
            studio.dj.aux.enabled = ! studio.dj.aux.enabled.load();
        };
        auxBtn.addMouseListener (this, false);
        setupKnob (auxLevel, 0, 1, 0.8, L ("Volume de l'entree ligne (OP-1)", "Line input volume (OP-1)"));
        auxLevel.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffff8c00));
        auxLevel.onValueChange = [this] { studio.dj.aux.fader = (float) auxLevel.getValue(); };
        for (auto* c : std::initializer_list<juce::Component*> { &fxType, &fxTarget, &fxOn, &beatDown, &beatUp, &dawSide, &cfxType, &recBtn, &auxBtn }) addAndMakeVisible (c);
        timerCallback();
        startTimerHz (30);
    }

    void DJMixerPanel::resized()
    {
        auto r = getLocalBounds().reduced (6);
        auto bottom = r.removeFromBottom (30);
        recBtn.setBounds (bottom.removeFromLeft (52).reduced (2, 3));
        auxLevel.setBounds (bottom.removeFromRight (30).reduced (1));
        auxBtn.setBounds (bottom.removeFromRight (50).reduced (2, 3));
        xfader.setBounds (bottom.withSizeKeepingCentre (std::min (220, bottom.getWidth() - 30), 26));
        r.removeFromBottom (4);
        const int centreW = juce::jlimit (110, 150, (int) (r.getWidth() * 0.38));
        const int colW = (r.getWidth() - centreW) / 2;
        auto colA = r.removeFromLeft (colW);
        auto colB = r.removeFromRight (colW);
        auto centre = r.reduced (4, 0);
        const int k = juce::jlimit (28, 44, colW / 2 - 6);

        for (int d = 0; d < 2; ++d)
        {
            auto c = d == 0 ? colA : colB;
            auto& st = strip[d];
            auto knobRow = [&] (juce::Slider* a, juce::Slider* b)
            {
                auto row = c.removeFromTop (k + 12);
                a->setBounds (row.removeFromLeft (row.getWidth() / 2).withSizeKeepingCentre (k, k).translated (0, -5));
                if (b) b->setBounds (row.withSizeKeepingCentre (k, k).translated (0, -5));
            };
            // de gauche à droite, pareil pour A et B : LOW  MID  HIGH, puis TRIM  FILTER
            {
                const int k3 = juce::jlimit (24, 40, c.getWidth() / 3 - 4);
                auto row = c.removeFromTop (k3 + 20);
                const int w3 = row.getWidth() / 3;
                st.low.setBounds (row.removeFromLeft (w3).withSizeKeepingCentre (k3, k3).translated (0, 1));
                st.mid.setBounds (row.removeFromLeft (w3).withSizeKeepingCentre (k3, k3).translated (0, 1));
                st.hi.setBounds (row.withSizeKeepingCentre (k3, k3).translated (0, 1));
            }
            knobRow (&st.trim, &st.filter);
            st.cue.setBounds (c.removeFromTop (24).reduced (8, 0));
            c.removeFromTop (4);
            auto fr = c;
            meterR[d] = fr.removeFromRight (8);
            st.fader.setBounds (fr.withSizeKeepingCentre (30, fr.getHeight()));
        }

        masterMeter = centre.removeFromTop (12);
        centre.removeFromTop (16);
        auto hp = centre.removeFromTop (k + 12);
        const int kk = std::min (k, centre.getWidth() / 2 - 4);
        hpLevel.setBounds (hp.removeFromLeft (hp.getWidth() / 2).withSizeKeepingCentre (kk, kk).translated (0, -5));
        hpMix.setBounds (hp.withSizeKeepingCentre (kk, kk).translated (0, -5));
        centre.removeFromTop (14);
        cfxType.setBounds (centre.removeFromTop (20)); centre.removeFromTop (14);
        fxType.setBounds (centre.removeFromTop (22)); centre.removeFromTop (3);
        auto br = centre.removeFromTop (22);
        beatDown.setBounds (br.removeFromLeft (24));
        beatUp.setBounds (br.removeFromRight (24));
        beatLabel = br;
        centre.removeFromTop (3);
        fxTarget.setBounds (centre.removeFromTop (22)); centre.removeFromTop (3);
        auto fl = centre.removeFromTop (kk + 4);
        fxLevel.setBounds (fl.removeFromLeft (fl.getWidth() / 2).withSizeKeepingCentre (kk, kk));
        fxOn.setBounds (fl.withSizeKeepingCentre (fl.getWidth() - 6, 24));
        dawSide.setBounds (centre.removeFromBottom (22).withTrimmedLeft (36));
    }

    void DJMixerPanel::timerCallback()
    {
        auto& dj = studio.dj;
        auto sync = [] (juce::Slider& s, double v) { if (! s.isMouseButtonDown() && std::abs (s.getValue() - v) > 1e-4) s.setValue (v, juce::dontSendNotification); };
        for (int d = 0; d < 2; ++d)
        {
            auto& st = strip[d];
            auto& deck = dj.deck (d);
            sync (st.trim, deck.trim.load()); sync (st.hi, deck.eqHi.load()); sync (st.mid, deck.eqMid.load());
            sync (st.low, deck.eqLow.load()); sync (st.filter, deck.filter.load()); sync (st.fader, deck.fader.load());
            st.cue.setToggleState (deck.pfl.load(), juce::dontSendNotification);
            st.cue.setButtonText (! deck.pfl.load() ? L ("CASQUE", "CUE") : deck.cueOnly.load() ? L ("CASQUE SEUL", "CUE ONLY") : L ("CASQUE+SALLE", "CUE+MASTER"));
        }
        sync (xfader, dj.crossfader.load());
        sync (hpLevel, dj.headphoneLevel.load());
        sync (hpMix, dj.headphoneMix.load());
        sync (fxLevel, dj.fxLevel.load());
        if (fxType.getSelectedItemIndex() != dj.fxType.load()) fxType.setSelectedItemIndex (dj.fxType.load(), juce::dontSendNotification);
        if (fxTarget.getSelectedItemIndex() != dj.fxTarget.load()) fxTarget.setSelectedItemIndex (dj.fxTarget.load(), juce::dontSendNotification);
        if (dawSide.getSelectedItemIndex() != dj.dawCrossfaderSide.load()) dawSide.setSelectedItemIndex (dj.dawCrossfaderSide.load(), juce::dontSendNotification);
        fxOn.setToggleState (dj.fxOn.load(), juce::dontSendNotification);
        if (cfxType.getSelectedItemIndex() != dj.colorFx.load()) cfxType.setSelectedItemIndex (dj.colorFx.load(), juce::dontSendNotification);
        recBtn.setToggleState (studio.isRecordingMix(), juce::dontSendNotification);
        recBtn.setButtonText (studio.isRecordingMix() ? formatTime (studio.mixRecordSeconds()).upToLastOccurrenceOf (".", false, false) : juce::String ("REC"));
        auxBtn.setToggleState (dj.aux.enabled.load(), juce::dontSendNotification);
        sync (auxLevel, dj.aux.fader.load());
        if (isShowing()) repaint();
    }

    int DJMixerPanel::deckOf (const juce::Component* c) const
    {
        for (int d = 0; d < 2; ++d)
        {
            auto& st = strip[d];
            for (const juce::Component* x : std::initializer_list<const juce::Component*> { &st.trim, &st.hi, &st.mid, &st.low, &st.filter, &st.fader, &st.cue })
                if (c == x || (c != nullptr && x->isParentOf (c))) return d;
        }
        if (c == &fxTarget || c == &fxOn || c == &fxLevel || c == &fxType)
            return studio.dj.fxTarget.load() < 2 ? studio.dj.fxTarget.load() : -1;   // effet sur A ou B
        return -1;
    }

    void DJMixerPanel::mouseDown (const juce::MouseEvent& e)
    {
        if (e.eventComponent != &auxBtn || ! e.mods.isPopupMenu()) return;
        auto& aux = studio.dj.aux;
        juce::PopupMenu m, inputs, side;
        for (int i = 0; i < 4; ++i) inputs.addItem (100 + i, L ("Entrees ", "Inputs ") + juce::String (i * 2 + 1) + "/" + juce::String (i * 2 + 2), true, aux.inputPair.load() == i);
        side.addItem (200, "THRU", true, aux.side.load() == 0);
        side.addItem (201, L ("Cote A", "Side A"), true, aux.side.load() == 1);
        side.addItem (202, L ("Cote B", "Side B"), true, aux.side.load() == 2);
        m.addItem (1, L ("Entree active dans le mix", "Input active in the mix"), true, aux.enabled.load());
        m.addItem (2, L ("Pre-ecoute au casque", "Cue in headphones"), true, aux.pfl.load());
        m.addSubMenu (L ("Entrees audio", "Audio inputs"), inputs);
        m.addSubMenu ("Crossfader", side);
        m.addSeparator();
        m.addItem (3, L ("Capturer les 4 dernieres mesures (boucle)", "Capture the last 4 bars (loop)"));
        m.addItem (4, L ("Capturer les 8 dernieres mesures (boucle)", "Capture the last 8 bars (loop)"));
        m.addSeparator();
        const auto outs = studio.midiClockOutputs();
        m.addItem (5, L ("Horloge MIDI ", "MIDI clock ") + (outs.isEmpty() ? L ("(aucun OP-1 detecte)", "(no OP-1 detected)") : "-> " + outs.joinIntoString (", ")), true, studio.midiClockOn.load());
        m.addItem (6, studio.midiClockRunning() ? L ("STOP horloge (sequenceurs)", "STOP clock (sequencers)") : L ("START horloge a la prochaine mesure", "START clock on the next bar"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&auxBtn), [this] (int r)
        {
            auto& a = studio.dj.aux;
            if (r == 1) a.enabled = ! a.enabled.load();
            if (r == 2) a.pfl = ! a.pfl.load();
            if (r == 3) studio.captureInputLoop (4);
            if (r == 4) studio.captureInputLoop (8);
            if (r == 5) studio.midiClockOn = ! studio.midiClockOn.load();
            if (r == 6) { if (studio.midiClockRunning()) studio.midiClockStop(); else studio.midiClockStart(); }
            if (r >= 100 && r < 104) a.inputPair = r - 100;
            if (r >= 200 && r < 203) a.side = r - 200;
        });
    }

    void DJMixerPanel::paint (juce::Graphics& g)
    {
        g.setColour (juce::Colour (0xff1f2226)); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1), 5);
        g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
        auto label = [&] (juce::Component& c, const juce::String& s)
        {
            g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
            g.drawText (s, c.getX() - 10, c.getBottom() - 2, c.getWidth() + 20, 11, juce::Justification::centred);
        };
        for (int d = 0; d < 2; ++d)
        {
            auto& st = strip[d];
            label (st.trim, "TRIM"); label (st.hi, "HI"); label (st.mid, "MID"); label (st.low, "LOW"); label (st.filter, "FILTER");
            // vumètre de voie
            auto m = meterR[d];
            g.setColour (Theme::bgDarker); g.fillRect (m);
            const float lv = juce::jlimit (0.0f, 1.0f, std::sqrt (studio.dj.deck (d).meter.load()));
            const int segs = 15;
            const float sh = m.getHeight() / (float) segs;
            for (int s = 0; s < segs; ++s)
            {
                if ((s + 1) / (float) segs > lv + 0.001f) break;
                g.setColour (s >= segs - 2 ? Theme::red : s >= segs - 5 ? juce::Colour (0xffffb020) : Theme::green);
                g.fillRect ((float) m.getX() + 1, m.getBottom() - (s + 1) * sh + 1, (float) m.getWidth() - 2, sh - 2);
            }
        }
        label (hpLevel, L ("CASQUE", "PHONES")); label (hpMix, "CUE/MST"); label (fxLevel, "LEVEL");
        g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
        g.drawText ("COLOR FX", cfxType.getX(), cfxType.getY() - 11, cfxType.getWidth(), 10, juce::Justification::centred);
        if (studio.dj.limiterReduction.load() > 0.3f)
        {
            g.setColour (Theme::red);
            g.drawText ("LIMIT -" + juce::String (studio.dj.limiterReduction.load(), 1), masterMeter.translated (0, 24), juce::Justification::centredTop);
        }
        if (studio.dj.aux.enabled)
        {
            const float lv = juce::jlimit (0.0f, 1.0f, std::sqrt (studio.dj.aux.meter.load()));
            g.setColour (juce::Colour (0xffff8c00).withAlpha (0.8f));
            g.fillRect (auxBtn.getX() + 2, auxBtn.getBottom() + 1, (int) ((auxBtn.getWidth() - 4) * lv), 2);
        }

        // master
        auto mm = masterMeter;
        g.setColour (Theme::textDim); g.drawText ("MASTER", mm.translated (0, 13), juce::Justification::centredTop);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = mm.removeFromTop (6).reduced (0, 1);
            g.setColour (Theme::bgDarker); g.fillRect (bar);
            const float pk = ch == 0 ? studio.engine.masterPeakL.load() : studio.engine.masterPeakR.load();
            const float v = juce::jlimit (0.0f, 1.0f, juce::jmap (gainToDb (pk), -48.0f, 3.0f, 0.0f, 1.0f));
            g.setColour (v > 0.94f ? Theme::red : Theme::green);
            g.fillRect (bar.withWidth ((int) (bar.getWidth() * v)));
        }
        g.setColour (Theme::textDim);
        g.drawText ("BEAT FX", fxType.getX(), fxType.getY() - 12, fxType.getWidth(), 11, juce::Justification::centred);
        static const char* beatNames[] = { "1/8", "1/4", "1/2", "3/4", "1", "2", "4" };
        g.setColour (Theme::text); g.setFont (Theme::font (13.0f, true));
        g.drawText (beatNames[juce::jlimit (0, 6, studio.dj.fxBeatIndex.load())], beatLabel, juce::Justification::centred);
        g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
        g.drawText ("DAW", dawSide.getX() - 36, dawSide.getY(), 34, dawSide.getHeight(), juce::Justification::centredRight);
        g.setColour (Theme::textDim); g.setFont (Theme::font (9.5f, true));
        g.drawText ("A", xfader.getX() - 14, xfader.getY(), 12, xfader.getHeight(), juce::Justification::centred);
        g.drawText ("B", xfader.getRight() + 2, xfader.getY(), 12, xfader.getHeight(), juce::Justification::centred);
    }

    //==============================================================================
    // Bibliothèque
    //==============================================================================
    namespace
    {
        enum Col { cColour = 1, cTitle, cArtist, cBpm, cKey, cEnergy, cTime, cRating, cMatch, cPlays, cGenre, cLufs, cAdded, cDeck, cShift };
        int libColumnFor (int col)
        {
            switch (col)
            {
                case cTitle: return Library::colTitle;     case cArtist: return Library::colArtist;
                case cBpm: return Library::colBpm;         case cKey: return Library::colKey;
                case cEnergy: return Library::colEnergy;   case cTime: return Library::colDuration;
                case cRating: return Library::colRating;   case cMatch: return Library::colMatch;
                case cPlays: return Library::colPlays;     case cGenre: return Library::colGenre;
                case cLufs: return Library::colLufs;       case cAdded: return Library::colAdded;
                case cColour: return Library::colColour;   case cShift: return Library::colShift;
                default: return -1;
            }
        }
    }

    LibraryPanel::LibraryPanel (Studio& s, bool preparation) : studio (s), prep (preparation)
    {
        addAndMakeVisible (sources);
        addAndMakeVisible (table);
        sources.setRowHeight (22);
        sources.setColour (juce::ListBox::backgroundColourId, Theme::bgDarker);
        table.setRowHeight (22);
        table.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff191b1e));
        table.setMultipleSelectionEnabled (true);
        auto& hd = table.getHeader();
        const int fl = juce::TableHeaderComponent::defaultFlags;
        hd.addColumn ("", cColour, 8, 8, 8, fl & ~juce::TableHeaderComponent::resizable);
        hd.addColumn (L ("Titre", "Title"), cTitle, 300, 80, 1200, fl);
        hd.addColumn (L ("Artiste", "Artist"), cArtist, 190, 60, 800, fl);
        hd.addColumn ("BPM", cBpm, 62, 50, 100, fl);
        hd.addColumn (L ("Ton", "Key"), cKey, 46, 40, 80, fl);
        hd.addColumn (L ("Accord", "Shift"), cShift, 56, 40, 90, fl);
        hd.addColumn (L ("Energie", "Energy"), cEnergy, 70, 50, 100, fl);
        hd.addColumn (L ("Duree", "Time"), cTime, 54, 44, 90, fl);
        hd.addColumn (L ("Note", "Rating"), cRating, 64, 50, 100, fl);
        hd.addColumn (L ("Affinite", "Match"), cMatch, 80, 50, 140, fl);
        hd.addColumn (L ("Jouee", "Plays"), cPlays, 46, 40, 80, fl);
        if (prep)
        {
            hd.addColumn ("Genre", cGenre, 110, 50, 300, fl);
            hd.addColumn ("LUFS", cLufs, 54, 44, 90, fl);
            hd.addColumn (L ("Ajout", "Added"), cAdded, 80, 60, 140, fl);
        }
        hd.addColumn ("Deck", cDeck, 40, 36, 60, fl & ~juce::TableHeaderComponent::sortable);

        search.setTextToShowWhenEmpty (L ("Rechercher (titre, artiste, genre, 8A...)", "Search (title, artist, genre, 8A...)"), Theme::textDim);
        search.onTextChange = [this] { studio.library->setSearch (search.getText().trim()); };
        search.onEscapeKey = [this] { search.clear(); studio.library->setSearch ({}); };
        addAndMakeVisible (search);
        for (auto* b : { &loadA, &loadB, &previewBtn, &importBtn, &keyFilter, &shiftFilter, &bpmFilter }) addAndMakeVisible (b);
        loadA.setColour (juce::TextButton::buttonColourId, Theme::deckA.darker (0.5f));
        loadB.setColour (juce::TextButton::buttonColourId, Theme::deckB.darker (0.5f));
        loadA.onClick = [this] { studio.loadDeck (0, selectedFile()); };
        loadB.onClick = [this] { studio.loadDeck (1, selectedFile()); };
        previewBtn.onClick = [this] { if (prep) studio.prepListen (selectedFile()); else studio.togglePreview (selectedFile()); };
        previewBtn.setTooltip (L ("Ecoute au casque (sortie CUE). Nouveau clic = stop. Charger sur un deck arrete l'ecoute.", "Listen in the headphones (CUE output). Click again = stop. Loading onto a deck stops the preview."));
        importBtn.setTooltip (L ("Importer des morceaux ou un dossier dans la collection (analyse automatique : BPM, grille, tonalite, loudness, energie)", "Import tracks or a folder into the collection (automatic analysis: BPM, beat grid, key, loudness, energy)"));
        importBtn.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (L ("Importer dans la collection", "Import into the collection"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac;*.ogg");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories
                                  | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this] (const juce::FileChooser& fc)
            {
                const auto files = fc.getResults();
                if (files.isEmpty()) return;
                studio.library->importFiles (files);
                studio.library->setSource ({ SourceKind::Collection, "Collection" });
                studio.status (L ("Import : analyse en cours (BPM, tonalite, loudness...)", "Import: analysing (BPM, key, loudness...)"));
            });
        };
        keyFilter.setClickingTogglesState (false);
        keyFilter.setTooltip (L ("N'affiche que les tonalites compatibles (Camelot) avec le morceau du deck MASTER", "Only shows keys compatible (Camelot) with the track on the MASTER deck"));
        keyFilter.setColour (juce::TextButton::buttonOnColourId, Theme::green.darker (0.3f));
        keyFilter.onClick = [this] { studio.library->setHarmonicFilter (! studio.library->harmonicFilter()); };
        shiftFilter.setClickingTogglesState (false);
        shiftFilter.setTooltip (L ("Morceaux qui s'accordent avec le deck MASTER, tels quels ou en changeant un peu leur tonalite :\n"
                                   "1er clic = harmoniques + transposables a +/-1 ton (2 demi-tons), 2e clic = jusqu'a +/-2 tons, 3e clic = tous.\n"
                                   "Colonne Accord :  =  meme tonalite (ou relative)   H  harmonique, se superpose tel quel\n"
                                   "+1 / -2  : nombre de demi-tons a appliquer (KEY +/- ou SYNC+TON) pour etre dans la meme tonalite.",
                                   "Tracks that fit the MASTER deck, as they are or with a small key shift:\n"
                                   "1st click = harmonic + shiftable by +/-1 tone (2 semitones), 2nd click = up to +/-2 tones, 3rd click = all.\n"
                                   "Shift column:  =  same key (or relative)   H  harmonic, mixes as it is\n"
                                   "+1 / -2  : semitones to apply (KEY +/- or KEY SYNC) to be in the same key."));
        shiftFilter.setColour (juce::TextButton::buttonOnColourId, Theme::green.darker (0.3f));
        shiftFilter.onClick = [this]
        {
            const int cur = studio.library->keyShiftFilter();
            studio.library->setKeyShiftFilter (cur == 0 ? 2 : cur == 2 ? 4 : 0);
        };
        bpmFilter.setClickingTogglesState (false);
        bpmFilter.setTooltip (L ("N'affiche que les BPM proches (+/-6 %, moitie et double inclus) du deck MASTER", "Only shows BPMs close to the MASTER deck (+/-6 %, half and double included)"));
        bpmFilter.setColour (juce::TextButton::buttonOnColourId, Theme::green.darker (0.3f));
        bpmFilter.onClick = [this] { studio.library->setBpmFilter (! studio.library->bpmFilter()); };
        colourFilter.addItem (L ("Toutes couleurs", "All colors"), 1);
        for (int c = 1; c <= 8; ++c) colourFilter.addItem (tagColourName (c), c + 1);
        colourFilter.setSelectedId (1, juce::dontSendNotification);
        colourFilter.onChange = [this] { studio.library->setColourFilter (colourFilter.getSelectedId() - 1); };
        addAndMakeVisible (colourFilter);
        info.setColour (juce::Label::textColourId, Theme::textDim);
        info.setFont (Theme::font (11.5f));
        addAndMakeVisible (info);

        if (prep)
        {
            addAndMakeVisible (addToFolderBtn);
            addAndMakeVisible (removeFromFolderBtn);
            addToFolderBtn.setColour (juce::TextButton::buttonColourId, Theme::accent.darker (0.6f));
            addToFolderBtn.setTooltip (L ("Ajoute les morceaux selectionnes a un dossier (ou en cree un). Astuce : glissez aussi des morceaux sur un dossier de la colonne de gauche.",
                                          "Adds the selected tracks to a playlist (or creates one). Tip: you can also drag tracks onto a playlist in the left column."));
            removeFromFolderBtn.setTooltip (L ("Retire les morceaux selectionnes du dossier affiche (ils restent dans la collection). Touche Suppr : pareil.",
                                               "Removes the selected tracks from the shown playlist (they stay in the collection). Delete key: same."));
            addToFolderBtn.onClick = [this] { addSelectionToFolderMenu (&addToFolderBtn); };
            removeFromFolderBtn.onClick = [this] { removeSelectionFromFolder(); };
        }
        if (! prep)
        {
            addAndMakeVisible (streamBtn);
            streamBtn.setColour (juce::TextButton::buttonColourId, Theme::red.darker (0.55f));
            streamBtn.setTooltip (L ("Un morceau pas prepare : recherche YouTube / SoundCloud, ou capture live de Spotify / d'un navigateur dans un deck",
                                     "A track that isn't prepared: YouTube / SoundCloud search, or live capture of Spotify / a browser into a deck"));
            streamBtn.onClick = [this]
            {
                if (streamWindow == nullptr) streamWindow = std::make_unique<StreamWindow> (studio);
                else { streamWindow->setVisible (true); streamWindow->toFront (true); }
            };
        }

        studio.library->addChangeListener (this);
        rebuild();
        startTimerHz (10);
    }

    LibraryPanel::~LibraryPanel() { studio.library->removeChangeListener (this); }

    void LibraryPanel::resized()
    {
        auto r = getLocalBounds();
        sources.setBounds (r.removeFromLeft (prep ? 210 : 170));
        auto bar = r.removeFromTop (30).reduced (4, 3);
        const int bw = bar.getWidth() > 900 ? 76 : 66;
        if (! prep) { streamBtn.setBounds (bar.removeFromRight (bw)); bar.removeFromRight (6); }
        else
        {
            removeFromFolderBtn.setBounds (bar.removeFromRight (bw + 50)); bar.removeFromRight (4);
            addToFolderBtn.setBounds (bar.removeFromRight (bw)); bar.removeFromRight (6);
        }
        search.setBounds (bar.removeFromLeft (juce::jlimit (120, 280, bar.getWidth() - 7 * (bw + 4) - 144 - 160))); bar.removeFromLeft (6);
        for (auto* b : { &loadA, &loadB, &previewBtn, &importBtn, &keyFilter, &shiftFilter, &bpmFilter })
        {
            b->setBounds (bar.removeFromLeft (b == &keyFilter || b == &shiftFilter ? bw + 14 : bw)); bar.removeFromLeft (4);
        }
        colourFilter.setBounds (bar.removeFromLeft (120)); bar.removeFromLeft (6);
        info.setBounds (bar);
        table.setBounds (r);
    }

    void LibraryPanel::paint (juce::Graphics& g) { g.fillAll (Theme::bgDark); }

    void LibraryPanel::paintOverChildren (juce::Graphics& g)
    {
        if (dropRow < 0) return;
        g.setColour (Theme::accent);
        if (dropRow == 9999) g.drawRect (table.getBounds(), 2);
        else
        {
            auto r = sources.getRowPosition (dropRow, true).translated (sources.getX(), sources.getY());
            g.drawRect (r, 2);
        }
    }

    void LibraryPanel::rebuild()
    {
        entries = studio.library->getEntries();
        srcs = studio.library->getSources();
        table.updateContent();
        sources.updateContent();
        sources.repaint();
        table.repaint();
        keyFilter.setToggleState (studio.library->harmonicFilter(), juce::dontSendNotification);
        removeFromFolderBtn.setEnabled (studio.library->getSource().kind == SourceKind::Playlist);
        {
            const int sf = studio.library->keyShiftFilter();
            shiftFilter.setToggleState (sf > 0, juce::dontSendNotification);
            shiftFilter.setButtonText (sf == 2 ? L ("H + 1 ton", "H + 1 tone") : sf == 4 ? L ("H + 2 tons", "H + 2 tones") : L ("Accord", "Key Shift"));
        }
        bpmFilter.setToggleState (studio.library->bpmFilter(), juce::dontSendNotification);
        colourFilter.setSelectedId (studio.library->colourFilter() + 1, juce::dontSendNotification);
        lastCursor = -1;
        timerCallback();
    }

    juce::File LibraryPanel::selectedFile() const
    {
        const int row = table.getSelectedRow();
        if (juce::isPositiveAndBelow (row, (int) entries.size())) return entries[(size_t) row].file;
        return {};
    }

    juce::Array<juce::File> LibraryPanel::selectedFiles() const
    {
        juce::Array<juce::File> f;
        const auto rows = table.getSelectedRows();
        for (int i = 0; i < rows.size(); ++i)
            if (juce::isPositiveAndBelow (rows[i], (int) entries.size())) f.add (entries[(size_t) rows[i]].file);
        return f;
    }

    juce::File LibraryPanel::plannedFrom() const
    {
        if (prep)
        {
            auto t = studio.dj.deck (DJEngine::prepDeck).getTrack();
            return t != nullptr ? t->file : juce::File();
        }
        return studio.library->getReferenceFile();
    }

    void LibraryPanel::timerCallback()
    {
        {
            const auto from = plannedFrom();
            auto nx = from != juce::File() ? studio.library->nextOf (from) : juce::StringArray();
            if (from != plannedSrc || nx != plannedNext) { plannedSrc = from; plannedNext = std::move (nx); table.repaint(); }
        }
        // Le curseur (Push 2 / DDJ) suit la sélection et inversement
        const int cur = studio.library->cursor.load();
        if (cur != lastCursor)
        {
            lastCursor = cur;
            if (juce::isPositiveAndBelow (cur, (int) entries.size()))
            {
                if (table.getSelectedRow() != cur) table.selectRow (cur);
                if (onSelection) onSelection (entries[(size_t) cur]);
            }
        }
        juce::String s = juce::String ((int) entries.size()) + L (" morceaux", " tracks");
        const int pend = studio.library->pendingAnalysis.load();
        const auto an = studio.library->analysingName();
        if (an.isNotEmpty()) s << L ("  |  Analyse : ", "  |  Analysing: ") << an << (pend > 1 ? " (+" + juce::String (pend - 1) + ")" : juce::String());
        if (studio.library->referenceBpm() > 0)
            s << L ("  |  Reference : ", "  |  Reference: ") << juce::String (studio.library->referenceBpm(), 1) << " BPM " << Keys::camelot (studio.library->referenceKey());
        if (studio.library->keyShiftFilter() > 0 && studio.library->referenceKey() >= 0)
            s << L ("  |  Accord :  = meme ton   H harmonique   +n/-n demi-tons a transposer", "  |  Shift:  = same key   H harmonic   +n/-n semitones to shift");
        info.setText (s, juce::dontSendNotification);
        if (isShowing()) table.repaint();
    }

    int LibraryPanel::getNumRows() { return (int) entries.size(); }

    void LibraryPanel::paintRowBackground (juce::Graphics& g, int row, int, int, bool selected)
    {
        if (selected) g.fillAll (Theme::accent.withAlpha (0.35f));
        else if (row % 2) g.fillAll (juce::Colour (0xff1d2024));
        // enchaînements prévus rangés sous le morceau chargé sur un deck : teinte du deck
        if (juce::isPositiveAndBelow (row, (int) entries.size()) && entries[(size_t) row].plannedDeck >= 0 && ! selected)
            g.fillAll (deckColour (entries[(size_t) row].plannedDeck).withAlpha (0.10f));
    }

    void LibraryPanel::paintCell (juce::Graphics& g, int row, int col, int w, int h, bool)
    {
        if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
        auto& e = entries[(size_t) row];
        int onDeck = -1;
        for (int d = 0; d < 2; ++d)
            if (auto t = studio.dj.deck (d).getTrack(); t != nullptr && t->file == e.file) onDeck = d;
        const auto txtCol = onDeck >= 0 ? deckColour (onDeck) : (e.playedThisRun() ? Theme::textDim : Theme::text);
        g.setColour (txtCol);
        g.setFont (Theme::font (12.5f, onDeck >= 0));
        auto right = juce::Justification::centredRight, left = juce::Justification::centredLeft;
        switch (col)
        {
            case cColour:
                if (e.colour > 0) { g.setColour (tagColour (e.colour)); g.fillRect (1, 2, 5, h - 4); }
                break;
            case cTitle:
            {
                int x = 4;
                const int rank = plannedNext.indexOf (e.path()) + 1;
                if (e.plannedDeck >= 0 && ! (prep && rank > 0))
                {
                    // rangé sous le morceau chargé sur le deck (enchaînement prévu en préparation)
                    const auto dc = deckColour (e.plannedDeck);
                    g.setColour (dc.withAlpha (0.7f)); g.fillRect (6, 0, 2, h);
                    const auto br = juce::Rectangle<float> (12, 3, 34, (float) h - 6);
                    g.setColour (dc); g.fillRoundedRectangle (br, 3);
                    g.setColour (juce::Colours::black); g.setFont (Theme::font (11.0f, true));
                    g.drawText (juce::String::fromUTF8 ("\xe2\x86\xb3") + juce::String (e.plannedRank), br, juce::Justification::centred);
                    g.setColour (txtCol); g.setFont (Theme::font (12.5f, onDeck >= 0));
                    x = 50;
                }
                else if (rank > 0)
                {
                    // enchaînement prévu (préparation) après le morceau de départ
                    const auto br = juce::Rectangle<float> (2, 3, 30, (float) h - 6);
                    g.setColour (juce::Colour (0xff35d0a0)); g.fillRoundedRectangle (br, 3);
                    g.setColour (juce::Colours::black); g.setFont (Theme::font (11.0f, true));
                    g.drawText (juce::String::fromUTF8 ("\xe2\x86\x92") + juce::String (rank), br, juce::Justification::centred);
                    g.setColour (txtCol); g.setFont (Theme::font (12.5f, onDeck >= 0));
                    x = 36;
                }
                g.drawText (e.title, x, 0, w - x - 4, h, left, true);
                break;
            }
            case cArtist: g.drawText (e.artist, 4, 0, w - 8, h, left, true); break;
            case cBpm:
                // BPM DE JEU (Préparation) : affiché à la place du BPM d'origine, avec une étoile
                if (e.playBpm > 0) { g.setColour (Theme::accent); g.drawText (juce::String (e.playBpm, 2) + "*", 2, 0, w - 6, h, right); }
                else g.drawText (e.bpm > 0 ? juce::String (e.bpm, 2) : (e.analysed ? "-" : "..."), 2, 0, w - 6, h, right);
                break;
            case cKey:
                if (e.key >= 0)
                {
                    const auto kr = juce::Rectangle<float> (3, 3, (float) w - 6, (float) h - 6);
                    const int rk = studio.library->referenceKey();
                    const bool compat = rk >= 0 && Keys::compatibility (rk, e.key) <= 1;
                    g.setColour (Keys::colour (e.key).withAlpha (compat || rk < 0 ? 1.0f : 0.45f)); g.fillRoundedRectangle (kr, 3);
                    g.setColour (juce::Colours::black); g.setFont (Theme::font (11.0f, true));
                    g.drawText (Keys::camelot (e.key), kr, juce::Justification::centred);
                }
                else g.drawText (e.analysed ? "-" : "...", 0, 0, w, h, juce::Justification::centred);
                break;
            case cShift:
            {
                // accord avec le deck MASTER : = même tonalité, H harmonique, +n / -n demi-tons à transposer
                int kind = 4;
                const auto code = studio.library->keyMatchCode (e, kind);
                if (code.isEmpty()) break;
                const auto c = kind == 0 ? juce::Colour (0xff40e070) : kind == 1 ? juce::Colour (0xff4fc3ff)
                             : kind == 2 ? juce::Colour (0xffd8e060) : kind == 3 ? juce::Colour (0xffe8a040) : Theme::textDim.withAlpha (0.6f);
                const auto br = juce::Rectangle<float> (4, 3, (float) w - 8, (float) h - 6);
                if (kind <= 2) { g.setColour (c.withAlpha (0.22f)); g.fillRoundedRectangle (br, 3); }
                g.setColour (c); g.setFont (Theme::font (12.0f, kind <= 2));
                g.drawText (code, br, juce::Justification::centred);
                break;
            }
            case cEnergy:
                if (e.energy > 0)
                    for (int k = 0; k < 10; ++k)
                    {
                        g.setColour (k < e.energy ? juce::Colour::fromHSV (0.33f - k * 0.033f, 0.8f, 0.9f, 1.0f) : Theme::panel);
                        g.fillRect (4 + k * ((w - 8) / 10), h / 2 - 4, (w - 8) / 10 - 1, 8);
                    }
                break;
            case cTime: g.drawText (e.duration > 0 ? juce::String ((int) e.duration / 60) + ":" + juce::String ((int) e.duration % 60).paddedLeft ('0', 2) : "", 2, 0, w - 6, h, right); break;
            case cRating:
                for (int k = 0; k < 5; ++k)
                {
                    g.setColour (k < e.rating ? juce::Colour (0xffffc040) : Theme::panel);
                    g.fillEllipse (4.0f + k * 11.0f, h * 0.5f - 4.0f, 8.0f, 8.0f);
                }
                break;
            case cMatch:
                if (studio.library->referenceBpm() > 0 && e.bpm > 0)
                {
                    const int sc = studio.library->matchScore (e);
                    g.setColour (juce::Colour::fromHSV (0.33f * sc / 100.0f, 0.75f, 0.85f, 1.0f));
                    g.fillRect (4, h / 2 - 4, (int) ((w - 8) * sc / 100.0f), 8);
                }
                break;
            case cPlays: g.drawText (e.playCount > 0 ? juce::String (e.playCount) : "", 2, 0, w - 6, h, right); break;
            case cGenre: g.drawText (e.genre, 4, 0, w - 8, h, left, true); break;
            case cLufs: g.drawText (e.lufs > -70 ? juce::String (e.lufs, 1) : "", 2, 0, w - 6, h, right); break;
            case cAdded: g.drawText (e.added > 0 ? juce::Time (e.added).formatted ("%d/%m/%y") : "", 2, 0, w - 6, h, right); break;
            case cDeck: g.drawText (onDeck == 0 ? "A" : onDeck == 1 ? "B" : "", 0, 0, w, h, juce::Justification::centred); break;
            default: break;
        }
    }

    void LibraryPanel::cellClicked (int row, int col, const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu()) { if (! table.isRowSelected (row)) table.selectRow (row); trackMenu (row); return; }
        if (col == cRating && juce::isPositiveAndBelow (row, (int) entries.size()))
        {
            const int stars = juce::jlimit (0, 5, (e.x - 2) / 11 + 1);
            const auto& en = entries[(size_t) row];
            studio.library->setRating (en.file, en.rating == stars ? 0 : stars);
        }
    }

    void LibraryPanel::trackMenu (int row)
    {
        if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
        const auto files = selectedFiles();
        const auto e = entries[(size_t) row];
        auto& lib = *studio.library;
        juce::PopupMenu m, pl, rating, colour;
        const auto names = lib.playlistNames();
        for (int i = 0; i < names.size(); ++i) pl.addItem (100 + i, names[i]);
        pl.addSeparator();
        pl.addItem (99, L ("Nouveau dossier...", "New playlist..."));
        for (int k = 0; k <= 5; ++k) rating.addItem (200 + k, k == 0 ? L ("Aucune", "None") : juce::String::repeatedString ("*", k), true, e.rating == k);
        for (int c = 0; c <= 8; ++c) colour.addItem (300 + c, tagColourName (c), true, e.colour == c);
        m.addItem (1, L ("Charger sur le deck A", "Load on deck A"));
        m.addItem (2, L ("Charger sur le deck B", "Load on deck B"));
        m.addItem (3, L ("Ecouter au casque", "Preview in headphones"));
        m.addItem (9, studio.upNext.contains (e.file) ? L ("Retirer de A SUIVRE", "Remove from UP NEXT") : L ("Ajouter a A SUIVRE (", "Add to UP NEXT (") + juce::String (studio.upNext.size() + 1) + ")");
        m.addItem (10, L ("PREPARER sur le deck ", "PREPARE on deck ") + (studio.freeDeck() == 0 ? "A" : "B") + L (" (volume 0, casque, SYNC)", " (volume 0, headphones, SYNC)"));
        m.addSeparator();
        // Enchaînements prévus : après le morceau du lecteur de préparation (Préparation) ou du deck master (DJ)
        const auto from = plannedFrom();
        if (from != juce::File() && from != e.file)
        {
            const auto fromName = lib.info (from).title.isNotEmpty() ? lib.info (from).title : from.getFileNameWithoutExtension();
            if (plannedNext.contains (e.path()))
                m.addItem (11, L ("Retirer des enchainements de \"", "Remove from the planned next tracks of \"") + fromName + "\"");
            else
                m.addItem (11, L ("Enchainer apres \"", "Play after \"") + fromName + "\""
                               + (files.size() > 1 ? " (" + juce::String (files.size()) + L (" morceaux)", " tracks)") : juce::String()));
        }
        if (! lib.nextOf (e.file).isEmpty())
            m.addItem (12, L ("Voir ses enchainements prevus (", "Show its planned next tracks (") + juce::String (lib.nextOf (e.file).size()) + ")");
        m.addSeparator();
        m.addSubMenu (L ("Ajouter au dossier", "Add to playlist"), pl);
        m.addSubMenu (L ("Note", "Rating"), rating);
        m.addSubMenu (L ("Couleur", "Color"), colour);
        m.addSeparator();
        if (! lib.contains (e.file)) m.addItem (4, L ("Importer dans la collection", "Import into the collection"));
        if (e.bpm > 0)
        {
            juce::PopupMenu bpmMenu;
            bpmMenu.addItem (20, L ("Saisir le BPM... (actuel ", "Enter BPM... (current ") + juce::String (e.bpm, 2) + ")");
            bpmMenu.addSeparator();
            bpmMenu.addItem (21, "x 2       -> " + juce::String (e.bpm * 2.0, 2));
            bpmMenu.addItem (22, "/ 2       -> " + juce::String (e.bpm / 2.0, 2));
            bpmMenu.addItem (23, "x 2/3   -> " + juce::String (e.bpm * 2.0 / 3.0, 2) + L ("  (ternaire compte trop vite)", "  (triplet counted too fast)"));
            bpmMenu.addItem (24, "x 3/2   -> " + juce::String (e.bpm * 1.5, 2));
            m.addSubMenu ("BPM", bpmMenu);
        }
        else m.addItem (20, L ("Saisir le BPM...", "Enter BPM..."));
        m.addItem (5, L ("Reanalyser (BPM, grille, tonalite)", "Reanalyse (BPM, grid, key)"));
        const auto src = lib.getSource();
        if (src.kind == SourceKind::Playlist) m.addItem (6, L ("Retirer du dossier \"", "Remove from playlist \"") + src.name + "\"");
        if (src.kind == SourceKind::Collection) m.addItem (7, L ("Retirer de la collection", "Remove from the collection"));
        m.addItem (8, L ("Afficher dans le Finder", "Show in Finder"));
        m.showMenuAsync (juce::PopupMenu::Options(), [this, files, e, src, from] (int r)
        {
            auto& lib = *studio.library;
            if (r == 11)
            {
                if (plannedNext.contains (e.path())) lib.removeNext (from, e.file);
                else lib.addNext (from, files);
                plannedNext = lib.nextOf (from); table.repaint();
                studio.status (L ("Enchainements apres ", "Planned after ") + lib.info (from).title + L (" : ", ": ") + juce::String (plannedNext.size()) + L (" morceau(x)", " track(s)"));
                return;
            }
            if (r == 12)
            {
                juce::String s;
                for (auto& n : lib.nextOf (e.file)) s << (s.isEmpty() ? "" : "  |  ") << lib.info (juce::File (n)).title;
                studio.status (L ("Apres ", "After ") + e.title + L (" : ", ": ") + s);
                return;
            }
            juce::StringArray paths;
            for (auto& f : files) paths.add (f.getFullPathName());
            if (r == 1) studio.loadDeck (0, e.file);
            if (r == 2) studio.loadDeck (1, e.file);
            if (r == 3) studio.togglePreview (e.file);
            if (r == 4) lib.importFiles (files);
            if (r == 5) lib.reanalyse (paths);
            if (r == 6) lib.removeFromPlaylist (src.index, paths);
            if (r == 7) lib.removeFromCollection (paths);
            if (r == 8) e.file.revealToUser();
            if (r == 9) for (auto& f : files) studio.toggleUpNext (f);
            if (r == 20) askBpm (e);
            if (r >= 21 && r <= 24)
            {
                const double k = r == 21 ? 2.0 : r == 22 ? 0.5 : r == 23 ? 2.0 / 3.0 : 1.5;
                for (auto& f : files)
                    if (const auto x = lib.info (f); x.bpm > 0) studio.setTrackBpm (f, x.bpm * k);
            }
            if (r == 10) { studio.upNext.removeFirstMatchingValue (e.file); studio.upNext.insert (0, e.file); studio.prepareNext(); }
            if (r == 99) askNewFolder (files);
            if (r >= 100 && r < 200)
            {
                lib.addToPlaylist (r - 100, files);
                studio.status (juce::String (files.size()) + L (" morceau(x) ajoute(s) au dossier ", " track(s) added to playlist ") + lib.playlistNames()[r - 100]);
            }
            if (r >= 200 && r < 206) for (auto& f : files) lib.setRating (f, r - 200);
            if (r >= 300 && r < 309) for (auto& f : files) lib.setColour (f, r - 300);
        });
    }

    void LibraryPanel::deleteKeyPressed (int)
    {
        juce::StringArray paths;
        for (auto& f : selectedFiles()) paths.add (f.getFullPathName());
        const auto src = studio.library->getSource();
        if (src.kind == SourceKind::Playlist && ! paths.isEmpty())
        {
            studio.library->removeFromPlaylist (src.index, paths);
            studio.status (juce::String (paths.size()) + L (" morceau(x) retire(s) du dossier ", " track(s) removed from playlist ") + src.name + L (" (toujours dans la collection)", " (still in the collection)"));
        }
    }

    void LibraryPanel::askBpm (const LibraryEntry& e)
    {
        const auto name = e.title.isNotEmpty() ? e.title : e.file.getFileNameWithoutExtension();
        auto* aw = new juce::AlertWindow ("BPM", L ("BPM de \"", "BPM of \"") + name + L ("\" (le temps 1 de la grille ne bouge pas ;\n"
                                          "l'analyse ne le remplacera plus) :", "\" (beat 1 of the grid does not move;\n"
                                          "the analysis will no longer replace it):"), juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("bpm", e.bpm > 0 ? juce::String (e.bpm, 2) : juce::String());
        aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton (L ("Annuler", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        const auto f = e.file;
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, f] (int res)
        {
            if (res != 1) return;
            const double b = aw->getTextEditorContents ("bpm").trim().replaceCharacter (',', '.').getDoubleValue();
            if (b < 40.0 || b > 300.0) { studio.status (L ("BPM invalide : entre 40 et 300", "Invalid BPM: between 40 and 300")); return; }
            studio.setTrackBpm (f, b);
        }), true);
    }

    void LibraryPanel::askNewFolder (const juce::Array<juce::File>& files)
    {
        auto& lib = *studio.library;
        auto* aw = new juce::AlertWindow (L ("Nouveau dossier", "New playlist"), files.isEmpty() ? L ("Nom du dossier :", "Playlist name:")
                                          : L ("Nom du dossier (", "Playlist name (") + juce::String (files.size()) + L (" morceau(x) y seront ajoutes) :", " track(s) will be added):"), juce::MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", L ("Dossier ", "Playlist ") + juce::String (lib.playlistNames().size() + 1));
        aw->addButton (L ("Creer", "Create"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        aw->addButton (L ("Annuler", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, files] (int res)
        {
            if (res != 1) return;
            auto name = aw->getTextEditorContents ("name").trim();
            if (name.isEmpty()) name = L ("Dossier ", "Playlist ") + juce::String (studio.library->playlistNames().size() + 1);
            const int i = studio.library->createPlaylist (name);
            if (! files.isEmpty()) studio.library->addToPlaylist (i, files);
            studio.status (L ("Dossier \"", "Playlist \"") + name + L ("\" cree", "\" created") + (files.isEmpty() ? L (" : glissez-y des morceaux, ou selectionnez-les puis + Dossier", ": drag tracks onto it, or select them then + Playlist")
                                                                   : L (" avec ", " with ") + juce::String (files.size()) + L (" morceau(x)", " track(s)")));
        }), true);
    }

    void LibraryPanel::addSelectionToFolderMenu (juce::Component* target)
    {
        const auto files = selectedFiles();
        if (files.isEmpty()) { studio.status (L ("Selectionnez d'abord des morceaux dans la liste (Cmd ou Maj + clic pour plusieurs)", "Select tracks in the list first (Cmd or Shift + click for several)")); return; }
        juce::PopupMenu m;
        const auto names = studio.library->playlistNames();
        m.addSectionHeader (L ("Ajouter ", "Add ") + juce::String (files.size()) + L (" morceau(x) au dossier", " track(s) to playlist"));
        for (int i = 0; i < names.size(); ++i) m.addItem (1 + i, names[i] + "  (" + juce::String (studio.library->playlistPaths (i).size()) + ")");
        if (! names.isEmpty()) m.addSeparator();
        m.addItem (1000, L ("Nouveau dossier...", "New playlist..."));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, files] (int r)
        {
            if (r == 1000) { askNewFolder (files); return; }
            if (r <= 0) return;
            studio.library->addToPlaylist (r - 1, files);
            studio.status (juce::String (files.size()) + L (" morceau(x) ajoute(s) au dossier ", " track(s) added to playlist ") + studio.library->playlistNames()[r - 1]);
        });
    }

    void LibraryPanel::removeSelectionFromFolder()
    {
        const auto src = studio.library->getSource();
        if (src.kind != SourceKind::Playlist) { studio.status (L ("Ouvrez d'abord un dossier dans la colonne de gauche", "Open a playlist in the left column first")); return; }
        if (selectedFiles().isEmpty()) { studio.status (L ("Selectionnez les morceaux a retirer du dossier", "Select the tracks to remove from the playlist")); return; }
        deleteKeyPressed (0);
    }

    void LibraryPanel::returnKeyPressed (int row)
    {
        if (juce::isPositiveAndBelow (row, (int) entries.size()))
            studio.loadDeck (studio.dj.deckA.playing && ! studio.dj.deckB.playing ? 1 : 0, entries[(size_t) row].file);
    }

    void LibraryPanel::cellDoubleClicked (int row, int, const juce::MouseEvent&)
    {
        if (! juce::isPositiveAndBelow (row, (int) entries.size())) return;
        const auto f = entries[(size_t) row].file;
        if (prep) { studio.prepListen (f); return; }      // Préparation : lecteur du bas
        // charge sur le deck qui n'est pas à l'antenne (A en priorité)
        studio.loadDeck (studio.dj.deckA.playing && ! studio.dj.deckB.playing ? 1 : 0, f);
    }

    void LibraryPanel::selectedRowsChanged (int row)
    {
        if (juce::isPositiveAndBelow (row, (int) entries.size()))
        {
            studio.library->cursor = lastCursor = row;
            if (onSelection) onSelection (entries[(size_t) row]);
        }
    }

    void LibraryPanel::sortOrderChanged (int col, bool forwards)
    {
        const int c = libColumnFor (col);
        if (c >= 0) studio.library->sortBy (c, forwards);
    }

    juce::var LibraryPanel::getDragSourceDescription (const juce::SparseSet<int>& rows)
    {
        if (rows.isEmpty() || ! juce::isPositiveAndBelow (rows[0], (int) entries.size())) return {};
        return encodeFile (entries[(size_t) rows[0]].file);
    }

    // ---- glisser-déposer : fichiers -> collection ; morceaux -> playlist ----
    int LibraryPanel::sourceRowAt (juce::Point<int> p) const
    {
        if (! sources.getBounds().contains (p)) return table.getBounds().contains (p) ? 9999 : -1;
        const int row = sources.getRowContainingPosition (p.x - sources.getX(), p.y - sources.getY());
        return row;
    }

    void LibraryPanel::itemDragMove (const SourceDetails& d)
    {
        const int r = sourceRowAt (d.localPosition.toInt());
        dropRow = (juce::isPositiveAndBelow (r, (int) srcs.size()) && srcs[(size_t) r].kind == SourceKind::Playlist) || r == (int) srcs.size() + 1 ? r : -1;
        repaint();
    }

    void LibraryPanel::itemDropped (const SourceDetails& d)
    {
        const int r = sourceRowAt (d.localPosition.toInt());
        dropRow = -1; repaint();
        auto p = decodeDrag (studio, d.description, d.sourceComponent.get());
        if (! p.isFile) return;
        juce::Array<juce::File> files;
        if (d.sourceComponent.get() == &table) files = selectedFiles();
        if (files.isEmpty()) files.add (p.file);
        auto& lib = *studio.library;
        if (juce::isPositiveAndBelow (r, (int) srcs.size()) && srcs[(size_t) r].kind == SourceKind::Playlist)
        {
            lib.addToPlaylist (srcs[(size_t) r].index, files);
            studio.status (juce::String (files.size()) + L (" morceau(x) ajoute(s) a ", " track(s) added to ") + lib.playlistNames()[srcs[(size_t) r].index]);
        }
        else if (r == (int) srcs.size() + 1) askNewFolder (files);
        else lib.importFiles (files);
    }

    void LibraryPanel::fileDragMove (const juce::StringArray&, int x, int y)
    {
        const int r = sourceRowAt ({ x, y });
        dropRow = (juce::isPositiveAndBelow (r, (int) srcs.size()) && srcs[(size_t) r].kind == SourceKind::Playlist) || r == 9999 || r == (int) srcs.size() + 1 ? r : -1;
        repaint();
    }

    void LibraryPanel::filesDropped (const juce::StringArray& files, int x, int y)
    {
        const int r = sourceRowAt ({ x, y });
        dropRow = -1; repaint();
        juce::Array<juce::File> fs;
        for (auto& f : files) fs.add (juce::File (f));
        auto& lib = *studio.library;
        lib.importFiles (fs);
        if (juce::isPositiveAndBelow (r, (int) srcs.size()) && srcs[(size_t) r].kind == SourceKind::Playlist) lib.addToPlaylist (srcs[(size_t) r].index, fs);
        else if (r == (int) srcs.size() + 1) lib.addToPlaylist (lib.createPlaylist (juce::File (files[0]).getFileNameWithoutExtension()), fs);
        studio.status (L ("Import de ", "Importing ") + juce::String (files.size()) + L (" element(s) : analyse en tache de fond", " item(s): analysing in the background"));
    }

    // ---- colonne des sources ----
    void LibraryPanel::SourcesModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
    {
        const int n = (int) p.srcs.size();
        if (row == n) { g.setColour (Theme::textDim); g.setFont (Theme::font (11.5f)); g.drawText (L ("+ Dossier du Mac (Finder)...", "+ Mac folder (Finder)..."), 10, 0, w - 12, h, juce::Justification::centredLeft); return; }
        if (row == n + 1)
        {
            g.setColour (Theme::accent.withAlpha (0.18f)); g.fillRoundedRectangle (4.0f, 2.0f, (float) w - 8, (float) h - 4, 3.0f);
            g.setColour (Theme::accent); g.setFont (Theme::font (12.5f, true));
            g.drawText (L ("+ Nouveau dossier", "+ New playlist"), 10, 0, w - 12, h, juce::Justification::centredLeft);
            return;
        }
        if (! juce::isPositiveAndBelow (row, n)) return;
        const auto& s = p.srcs[(size_t) row];
        const bool cur = s == p.studio.library->getSource();
        if (cur) g.fillAll (Theme::panelLight);
        // séparateurs de groupes
        if (row > 0 && p.srcs[(size_t) row - 1].kind != s.kind) { g.setColour (Theme::outline); g.drawHorizontalLine (0, 4.0f, (float) w - 4); }
        const char* icon = s.kind == SourceKind::Collection ? "\xe2\x97\x89 " : s.kind == SourceKind::Suggestions ? "\xe2\x9c\xa6 "
                         : s.kind == SourceKind::Playlist ? "\xe2\x99\xab " : s.kind == SourceKind::History ? "\xe2\x86\xba " : "\xe2\x96\xb8 ";
        g.setColour (cur ? Theme::text : s.kind == SourceKind::Suggestions ? Theme::green : Theme::textDim);
        g.setFont (Theme::font (12.5f, cur || s.kind == SourceKind::Collection));
        const auto label = juce::String (juce::CharPointer_UTF8 (icon)) + s.name;
        if (s.kind == SourceKind::Playlist)
        {
            // nombre de morceaux du dossier
            const auto cnt = juce::String (p.studio.library->playlistPaths (s.index).size());
            g.drawText (label, 8, 0, w - 44, h, juce::Justification::centredLeft, true);
            g.setColour (Theme::textDim); g.setFont (Theme::font (11.0f));
            g.drawText (cnt, w - 40, 0, 34, h, juce::Justification::centredRight);
        }
        else g.drawText (label, 8, 0, w - 10, h, juce::Justification::centredLeft, true);
    }

    void LibraryPanel::SourcesModel::listBoxItemClicked (int row, const juce::MouseEvent& e)
    {
        const int n = (int) p.srcs.size();
        auto& lib = *p.studio.library;
        if (row == n)
        {
            p.chooser = std::make_unique<juce::FileChooser> (L ("Dossier de musique", "Music folder"), juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            p.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (! f.isDirectory()) return;
                p.studio.library->addRoot (f);
                p.studio.library->setFolder (f);
            });
            return;
        }
        if (row == n + 1) { p.askNewFolder ({}); return; }
        if (! juce::isPositiveAndBelow (row, n)) return;
        if (e.mods.isPopupMenu()) { p.sourceMenu (row); return; }
        lib.setSource (p.srcs[(size_t) row]);
    }

    void LibraryPanel::sourceMenu (int row)
    {
        const auto s = srcs[(size_t) row];
        auto& lib = *studio.library;
        juce::PopupMenu m;
        if (s.kind == SourceKind::Playlist) { m.addItem (1, L ("Renommer...", "Rename...")); m.addItem (2, L ("Supprimer le dossier (les morceaux restent dans la collection)", "Delete playlist (tracks stay in the collection)")); }
        if (s.kind == SourceKind::Folder) { m.addItem (3, L ("Importer tout le dossier dans la collection", "Import the whole folder into the collection")); m.addItem (4, L ("Retirer de la liste", "Remove from the list")); }
        if (s.kind == SourceKind::History) m.addItem (5, L ("Creer un dossier a partir de cet historique", "Create a playlist from this history"));
        m.showMenuAsync (juce::PopupMenu::Options(), [this, s] (int r)
        {
            auto& lib = *studio.library;
            if (r == 1)
            {
                auto* aw = new juce::AlertWindow (L ("Renommer le dossier", "Rename playlist"), {}, juce::MessageBoxIconType::NoIcon);
                aw->addTextEditor ("name", lib.playlistNames()[s.index]);
                aw->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                aw->addButton (L ("Annuler", "Cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
                aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, s] (int res)
                {
                    if (res == 1) studio.library->renamePlaylist (s.index, aw->getTextEditorContents ("name"));
                }), true);
            }
            if (r == 2) lib.deletePlaylist (s.index);
            if (r == 3) { lib.importFiles ({ s.folder }); studio.status (L ("Import du dossier ", "Importing folder ") + s.folder.getFileName()); }
            if (r == 4) lib.removeRoot (s.folder);
            if (r == 5)
            {
                juce::Array<juce::File> fs;
                for (auto& x : lib.historyPaths (s.index)) fs.add (juce::File (x));
                lib.addToPlaylist (lib.createPlaylist (s.name), fs);
            }
        });
        juce::ignoreUnused (lib);
    }

    //==============================================================================
    // Vue DJ
    //==============================================================================
    DJView::DJView (Studio& s)
        : StudioView (s), zoomA (s, 0), zoomB (s, 1), deckA (s, 0), deckB (s, 1), mixer (s), library (s), sampler (s)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &zoomA, &zoomB, &deckA, &deckB, &mixer, &library, &libTab, &samplerTab }) addAndMakeVisible (c);
        addChildComponent (sampler);
        for (auto* b : { &libTab, &samplerTab }) { b->setClickingTogglesState (false); b->setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight); }
        libTab.onClick = [this] { showSampler (false); };
        samplerTab.onClick = [this] { showSampler (true); };
        samplerTab.setTooltip (L ("Pads one-shot (kick, clap...), boucles du DAW et de Splice calees sur le deck MASTER", "One-shot pads (kick, clap...), DAW and Splice loops synced to the MASTER deck"));
        showSampler (false);
        setWantsKeyboardFocus (false);
        addMouseListener (&toucher, true);
    }

    void DJView::DeckToucher::mouseDown (const juce::MouseEvent& e)
    {
        for (auto* c = e.eventComponent; c != nullptr && c != &v; c = c->getParentComponent())
        {
            if (c == &v.deckA || c == &v.zoomA) { v.studio.touchDeck (0); return; }
            if (c == &v.deckB || c == &v.zoomB) { v.studio.touchDeck (1); return; }
            if (c == &v.mixer) { v.studio.touchDeck (v.mixer.deckOf (e.eventComponent)); return; }
        }
    }

    void DJView::resized()
    {
        auto r = getLocalBounds().reduced (4);
        auto waves = r.removeFromTop (juce::jlimit (110, 200, (int) (r.getHeight() * 0.22)));
        const int wh = (waves.getHeight() - 18) / 2;
        zoomA.setBounds (waves.removeFromTop (wh));
        phaseArea = waves.removeFromTop (18);
        zoomB.setBounds (waves.removeFromTop (wh));
        r.removeFromTop (4);
        auto decks = r.removeFromTop (juce::jlimit (250, 360, (int) (r.getHeight() * 0.56)));
        r.removeFromTop (4);
        const int mixW = juce::jlimit (300, 400, (int) (decks.getWidth() * 0.27));
        const int dw = (decks.getWidth() - mixW) / 2;
        deckA.setBounds (decks.removeFromLeft (dw));
        deckB.setBounds (decks.removeFromRight (dw));
        mixer.setBounds (decks.reduced (4, 0));
        auto tabs = r.removeFromTop (22);
        libTab.setBounds (tabs.removeFromLeft (130));
        samplerTab.setBounds (tabs.removeFromLeft (170));
        r.removeFromTop (2);
        library.setBounds (r);
        sampler.setBounds (r);
    }

    void DJView::showSampler (bool on)
    {
        library.setVisible (! on);
        sampler.setVisible (on);
        libTab.setToggleState (! on, juce::dontSendNotification);
        samplerTab.setToggleState (on, juce::dontSendNotification);
    }

    void DJView::paint (juce::Graphics& g)
    {
        g.fillAll (Theme::bgDark);

        // Phase-mètre : temps dans la mesure de chaque deck vs l'horloge maître du DAW
        auto pa = phaseArea.reduced (0, 2);
        g.setColour (Theme::bgDarker); g.fillRect (pa);
        const double clock = studio.engine.getClockBeats();
        auto cells = [&] (juce::Rectangle<int> r, int active, juce::Colour c)
        {
            const int cw = r.getWidth() / 4;
            for (int k = 0; k < 4; ++k)
            {
                auto cell = juce::Rectangle<int> (r.getX() + k * cw + 1, r.getY() + 2, cw - 2, r.getHeight() - 4);
                g.setColour (k == active ? (k == 0 ? Theme::red : c) : Theme::panel);
                g.fillRect (cell);
            }
        };
        const int w = pa.getWidth();
        auto aR = juce::Rectangle<int> (pa.getX() + 30, pa.getY(), w / 4, pa.getHeight());
        auto cR = juce::Rectangle<int> (pa.getCentreX() - w / 12, pa.getY(), w / 6, pa.getHeight());
        auto bR = juce::Rectangle<int> (pa.getRight() - 30 - w / 4, pa.getY(), w / 4, pa.getHeight());
        cells (cR, (((int) std::floor (clock)) % 4 + 4) % 4, Theme::text);
        g.setFont (Theme::font (10.0f, true));
        g.setColour (Theme::textDim);
        g.drawText (juce::String (studio.project.bpm.load(), 2) + " BPM", cR.translated (cR.getWidth() + 4, 0).withWidth (70), juce::Justification::centredLeft);
        for (int d = 0; d < 2; ++d)
        {
            auto& deck = studio.dj.deck (d);
            auto t = deck.getTrack();
            auto rr = d == 0 ? aR : bR;
            if (t == nullptr || t->bpm <= 0) { cells (rr, -1, deckColour (d)); continue; }
            const double beats = (deck.positionSeconds() - t->firstBeat) / t->beatSeconds();
            cells (rr, (((int) std::floor (beats)) % 4 + 4) % 4, deckColour (d));
            double diff = deck.beatPhase() - (clock - std::floor (clock));
            if (diff > 0.5) diff -= 1.0;
            if (diff < -0.5) diff += 1.0;
            g.setColour (std::abs (diff) < 0.03 ? Theme::green : Theme::accent);
            g.drawText ((diff >= 0 ? "+" : "") + juce::String (diff, 2),
                        d == 0 ? rr.translated (rr.getWidth() + 4, 0).withWidth (44) : rr.translated (-48, 0).withWidth (44),
                        d == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight);
        }
        g.setColour (Theme::deckA); g.drawText ("A", pa.getX() + 4, pa.getY(), 20, pa.getHeight(), juce::Justification::centredLeft);
        g.setColour (Theme::deckB); g.drawText ("B", pa.getRight() - 24, pa.getY(), 20, pa.getHeight(), juce::Justification::centredRight);
    }

    void DJView::tick()
    {
        deckA.refresh();
        deckB.refresh();
        repaint (phaseArea);
    }

    bool DJView::keyPressed (const juce::KeyPress&) { return false; }
}
