#pragma once

#include "display_bridge.h"

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cvstguitimer.h"

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Live scrolling ring-buffer waveform with texture grain overlays.
//------------------------------------------------------------------------
class WaveformView : public VSTGUI::CView
{
public:
	explicit WaveformView (const VSTGUI::CRect& size)
	: CView (size)
	{
		mTimer = VSTGUI::owned (new VSTGUI::CVSTGUITimer (
		    [this] (VSTGUI::CVSTGUITimer*) {
			    if (isAttached ())
				    invalid ();
		    },
		    33, true));
	}

	~WaveformView () override
	{
		if (mTimer)
		{
			mTimer->stop ();
			mTimer = nullptr;
		}
	}

	void setBridge (DisplayBridge* bridge) { mBridge = bridge; }
	DisplayBridge* getBridge () const { return mBridge; }

	void draw (VSTGUI::CDrawContext* ctx) override
	{
		using namespace VSTGUI;

		const CRect r = getViewSize ();
		ctx->setDrawMode (kAntiAliasing);

		// Background (lighter blue glass over photo)
		ctx->setFillColor (CColor (0x07, 0x1a, 0x30, 0xc8));
		ctx->drawRect (r, kDrawFilled);

		// Frame
		ctx->setFrameColor (CColor (0x9e, 0xc8, 0xec, 0xff));
		ctx->setLineWidth (1.5);
		ctx->drawRect (r, kDrawStroked);

		DisplaySnapshot snap;
		if (!mBridge || !mBridge->copyLatest (snap) || snap.numBins < 2)
		{
			ctx->setFontColor (CColor (0xc8, 0xdc, 0xf0, 0xff));
			ctx->setFont (kNormalFontSmall);
			ctx->drawString ("buffer", r.getCenter ());
			setDirty (false);
			return;
		}

		const CCoord left = r.left + 2;
		const CCoord right = r.right - 2;
		const CCoord top = r.top + 2;
		const CCoord bottom = r.bottom - 2;
		const CCoord midY = (top + bottom) * 0.5;
		const CCoord halfH = (bottom - top) * 0.5;
		const CCoord width = right - left;

		// Grain overlays (behind waveform stroke)
		for (int i = 0; i < snap.numGrains; ++i)
		{
			const auto& g = snap.grains[i];
			const CCoord x0 = left + g.x0 * width;
			const CCoord x1 = left + g.x1 * width;
			const CCoord ampH = halfH * std::min (1.f, g.amp * 0.9f + 0.15f);
			CRect gr (x0, midY - ampH, std::max (x1, x0 + 1.0), midY + ampH);

			const uint8_t alpha = static_cast<uint8_t> (50 + 160 * std::min (1.f, g.amp));
			ctx->setFillColor (CColor (0xc4, 0xe4, 0xff, alpha));
			ctx->drawRect (gr, kDrawFilled);

			// Playhead tick at grain centre
			const CCoord xc = (x0 + x1) * 0.5;
			ctx->setFrameColor (CColor (0xf8, 0xfb, 0xff, static_cast<uint8_t> (120 + 135 * g.amp)));
			ctx->setLineWidth (1.0);
			ctx->drawLine (CPoint (xc, midY - ampH), CPoint (xc, midY + ampH));
		}

		// Midline
		ctx->setFrameColor (CColor (0x4a, 0x6e, 0x94, 0xff));
		ctx->setLineWidth (1.0);
		ctx->drawLine (CPoint (left, midY), CPoint (right, midY));

		// Waveform (mirrored peaks)
		ctx->setFrameColor (CColor (0xe8, 0xf4, 0xff, 0xff));
		ctx->setLineWidth (1.25);

		auto yFor = [&] (float peak) {
			const float p = std::min (1.f, peak * 1.4f);
			return midY - halfH * p;
		};
		auto yForLo = [&] (float peak) {
			const float p = std::min (1.f, peak * 1.4f);
			return midY + halfH * p;
		};

		for (int b = 1; b < snap.numBins; ++b)
		{
			const CCoord x0 = left + (static_cast<CCoord> (b - 1) / (snap.numBins - 1)) * width;
			const CCoord x1 = left + (static_cast<CCoord> (b) / (snap.numBins - 1)) * width;
			ctx->drawLine (CPoint (x0, yFor (snap.bins[b - 1])), CPoint (x1, yFor (snap.bins[b])));
			ctx->drawLine (CPoint (x0, yForLo (snap.bins[b - 1])), CPoint (x1, yForLo (snap.bins[b])));
		}

		// Soft fill between upper envelope and midline
		ctx->setFillColor (CColor (0xc4, 0xe4, 0xff, 0x40));
		for (int b = 0; b < snap.numBins; ++b)
		{
			const CCoord x = left + (static_cast<CCoord> (b) / (snap.numBins - 1)) * width;
			const CCoord y = yFor (snap.bins[b]);
			ctx->drawRect (CRect (x, y, x + 1.5, midY), kDrawFilled);
		}

		// "now" edge marker (newest = right)
		ctx->setFrameColor (CColor (0xf8, 0xfb, 0xff, 0x99));
		ctx->setLineWidth (1.0);
		ctx->drawLine (CPoint (right - 1, top), CPoint (right - 1, bottom));

		setDirty (false);
	}

	CLASS_METHODS (WaveformView, CView)

private:
	DisplayBridge* mBridge = nullptr;
	VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> mTimer;
};

} // namespace AeolianUnderstory
