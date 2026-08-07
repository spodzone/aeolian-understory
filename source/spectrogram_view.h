#pragma once

#include "display_bridge.h"

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/cstring.h"

#include <algorithm>
#include <cstdio>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Scrolling spectrogram (oldest left → newest right, low freq at bottom).
//------------------------------------------------------------------------
class SpectrogramView : public VSTGUI::CView
{
public:
	explicit SpectrogramView (const VSTGUI::CRect& size)
	: CView (size)
	{
		mTimer = VSTGUI::owned (new VSTGUI::CVSTGUITimer (
		    [this] (VSTGUI::CVSTGUITimer*) {
			    if (isAttached ())
				    invalid ();
		    },
		    33, true));
	}

	~SpectrogramView () override
	{
		if (mTimer)
		{
			mTimer->stop ();
			mTimer = nullptr;
		}
	}

	void setBridge (DisplayBridge* bridge) { mBridge = bridge; }

	void draw (VSTGUI::CDrawContext* ctx) override
	{
		using namespace VSTGUI;

		const CRect r = getViewSize ();
		ctx->setDrawMode (kAntiAliasing);

		ctx->setFillColor (CColor (0x07, 0x1a, 0x30, 0xc8));
		ctx->drawRect (r, kDrawFilled);
		ctx->setFrameColor (CColor (0x9e, 0xc8, 0xec, 0xff));
		ctx->setLineWidth (1.5);
		ctx->drawRect (r, kDrawStroked);

		DisplaySnapshot snap;
		if (!mBridge || !mBridge->copyLatest (snap) || snap.specFilled < 2)
		{
			ctx->setFontColor (CColor (0xc8, 0xdc, 0xf0, 0xff));
			ctx->setFont (kNormalFontSmall);
			ctx->drawString ("spectrogram", r.getCenter ());
			setDirty (false);
			return;
		}

		const CCoord left = r.left + 2;
		const CCoord right = r.right - 2;
		const CCoord top = r.top + 2;
		const CCoord bottom = r.bottom - 2;
		const CCoord width = right - left;
		const CCoord height = bottom - top;
		const int cols = DisplaySnapshot::kSpecCols;
		const int rows = DisplaySnapshot::kSpecRows;
		const int filled = std::min (snap.specFilled, cols);

		const CCoord colW = width / static_cast<CCoord> (cols);
		const CCoord rowH = height / static_cast<CCoord> (rows);

		for (int c = 0; c < filled; ++c)
		{
			// Map so newest is at the right edge
			const int srcCol = (snap.specWrite - filled + c + cols * 2) % cols;
			const CCoord x = left + (static_cast<CCoord> (c) / cols) * width;
			for (int row = 0; row < rows; ++row)
			{
				const float v = snap.spectrum[srcCol * rows + row];
				if (v < 0.02f)
					continue;
				const uint8_t a = static_cast<uint8_t> (std::min (255.f, 55.f + v * 200.f));
				// Brighter ice → cool-white (blue-led, not purple)
				const uint8_t bch = static_cast<uint8_t> (std::min (255.f, 130.f + v * 125.f));
				const uint8_t gch = static_cast<uint8_t> (std::min (255.f, 90.f + v * 140.f));
				const uint8_t rch = static_cast<uint8_t> (std::min (255.f, 55.f + v * 130.f));
				ctx->setFillColor (CColor (rch, gch, bch, a));
				const CCoord y = bottom - (row + 1) * rowH;
				ctx->drawRect (CRect (x, y, x + colW + 0.5, y + rowH + 0.5), kDrawFilled);
			}
		}

		// Gate / tonality readouts
		char line[96];
		std::snprintf (line, sizeof (line), "tonality %.2f   gate %.2f   f0 %.0f  f1 %.0f Hz",
		               snap.tonality, snap.gate, snap.f0Hz, snap.f1Hz);
		ctx->setFontColor (CColor (0xf8, 0xfb, 0xff, 0xee));
		ctx->setFont (kNormalFontSmall);
		ctx->drawString (line, CPoint (left + 6, top + 14));

		// Red = f0, amber = f1 on the newest column
		auto drawPitchDot = [&] (float hz, CColor fill, CColor frame, CCoord xOff) {
			if (hz <= 20.f || snap.specMaxHz <= snap.specMinHz)
				return;
			const float t = std::log (hz / snap.specMinHz)
			                / std::log (snap.specMaxHz / snap.specMinHz);
			const float tc = std::clamp (t, 0.f, 1.f);
			const CCoord y = bottom - static_cast<CCoord> (tc) * height;
			const CCoord x = right - colW * 0.5 + xOff;
			ctx->setFillColor (fill);
			ctx->drawEllipse (CRect (x - 4, y - 4, x + 4, y + 4), kDrawFilled);
			ctx->setFrameColor (frame);
			ctx->setLineWidth (1.0);
			ctx->drawEllipse (CRect (x - 4, y - 4, x + 4, y + 4), kDrawStroked);
		};
		drawPitchDot (snap.f0Hz, CColor (0xe0, 0x38, 0x38, 0xff), CColor (0xff, 0xcc, 0xcc, 0xff), 0);
		drawPitchDot (snap.f1Hz, CColor (0xf0, 0xb0, 0x40, 0xff), CColor (0xff, 0xe8, 0xb0, 0xff), -8);

		if (snap.gate > 0.4f)
		{
			ctx->setFillColor (CColor (0x40, 0x60, 0xc0, static_cast<uint8_t> (40 + 80 * snap.gate)));
			ctx->drawRect (CRect (left, top, right, bottom), kDrawFilled);
			ctx->setFontColor (CColor (0xf8, 0xfb, 0xff, 0xff));
			ctx->drawString ("MUTE", CPoint (right - 48, top + 14));
		}

		setDirty (false);
	}

	CLASS_METHODS (SpectrogramView, CView)

private:
	DisplayBridge* mBridge = nullptr;
	VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> mTimer;
};

} // namespace AeolianUnderstory
