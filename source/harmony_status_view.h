#pragma once

#include "display_bridge.h"
#include "harmony_engine.h"
#include "pitch_utils.h"

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cvstguitimer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace AeolianUnderstory {

//------------------------------------------------------------------------
// Live Out range + "Output chord: <note> <pattern>" status line.
//------------------------------------------------------------------------
class HarmonyStatusView : public VSTGUI::CView
{
public:
	explicit HarmonyStatusView (const VSTGUI::CRect& size)
	: CView (size)
	{
		mTimer = VSTGUI::owned (new VSTGUI::CVSTGUITimer (
		    [this] (VSTGUI::CVSTGUITimer*) {
			    if (isAttached ())
				    invalid ();
		    },
		    100, true));
	}

	~HarmonyStatusView () override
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

		DisplaySnapshot snap;
		float outLo = 82.41f;
		float outHi = 1318.51f;
		float f0 = 0.f;
		float f1 = 0.f;
		int pattern = kChordMaj;
		float blend = 0.f;
		bool held = false;
		bool midi = false;
		int nVoices = 4;
		if (mBridge && mBridge->copyLatest (snap))
		{
			outLo = snap.outMinHz;
			outHi = snap.outMaxHz;
			f0 = snap.f0Hz;
			f1 = snap.f1Hz;
			pattern = snap.chordPattern;
			blend = snap.followPatternBlend;
			held = snap.freezeHarmony;
			midi = snap.midiMode;
			nVoices = std::max (1, snap.voiceCount);
		}

		char note[16];
		hzToNoteName (f0, note, sizeof (note));
		char note1[16];
		hzToNoteName (f1, note1, sizeof (note1));
		char dyad[40];
		if (f1 > 20.f)
			std::snprintf (dyad, sizeof (dyad), "%s+%s", note, note1);
		else
			std::snprintf (dyad, sizeof (dyad), "%s", note);
		char loName[16];
		char hiName[16];
		hzToNoteName (outLo, loName, sizeof (loName));
		hzToNoteName (outHi, hiName, sizeof (hiName));

		char line[160];
		const char* mode = (blend < 0.33f) ? "Follow" : (blend > 0.66f) ? "Pattern" : "Blend";
		if (held)
			std::snprintf (line, sizeof (line), "Out %s–%s    Output chord: %s %s    HOLD", loName,
			               hiName, dyad, HarmonyEngine::chordPatternName (pattern));
		else if (midi)
			std::snprintf (line, sizeof (line),
			               "MIDI OUT active  chord %s %s  ch1–%d  (NOT audio L/R/1 — find Harmony MIDI)",
			               dyad, HarmonyEngine::chordPatternName (pattern), nVoices);
		else
			std::snprintf (line, sizeof (line),
			               "Out %s–%s    Output chord: %s %s    %s %.0f%%", loName, hiName, dyad,
			               HarmonyEngine::chordPatternName (pattern), mode,
			               static_cast<double> (blend * 100.f));

		ctx->setFontColor (CColor (0xc8, 0xdc, 0xf0, 0xff));
		ctx->setFont (kNormalFontSmall);
		ctx->drawString (line, CPoint (r.left, r.top + 12));
		setDirty (false);
	}

	CLASS_METHODS (HarmonyStatusView, CView)

private:
	DisplayBridge* mBridge = nullptr;
	VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> mTimer;
};

} // namespace AeolianUnderstory
