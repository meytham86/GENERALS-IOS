// On-screen camera stick for touch devices.
//
// Pure layout / input logic: no engine or SDL dependency, so it can be unit
// tested on any host. All coordinates are window points (not pixels).

#pragma once

#include <math.h>
#include <stdint.h>

struct TouchStickCircle
{
	float x, y, r;
	bool contains(float px, float py, float slop) const
	{
		const float dx = px - x, dy = py - y, reach = r * slop;
		return dx * dx + dy * dy <= reach * reach;
	}
};

struct TouchStickLayout
{
	TouchStickCircle stick, zoomIn, zoomOut, toggle;
};

class TouchStick
{
public:
	enum { SIZE_SMALL, SIZE_MEDIUM, SIZE_LARGE, SIZE_COUNT };
	enum Control { NONE, STICK, ZOOM_IN, ZOOM_OUT, TOGGLE, CONTROL_COUNT };

	// Settings changed by the player, saved by the owner when 'dirty' is set.
	int size = SIZE_MEDIUM;
	bool shown = true;
	bool dirty = false;

	// Everything stays above the control bar (bottom 30% of the screen).
	void setLayout(float w, float h, float insetLeft, float insetRight)
	{
		static const float radii[SIZE_COUNT] = { 42.0f, 55.0f, 70.0f };
		const float left = (insetLeft > 12.0f ? insetLeft : 12.0f) + 16.0f;
		const float right = w - (insetRight > 12.0f ? insetRight : 12.0f) - 28.0f;
		const float bottom = h * 0.69f - 10.0f;
		const float r = radii[size];

		m_layout.stick = { left + r, bottom - r, r };
		m_layout.toggle = { left + 16.0f, bottom - 2.0f * radii[SIZE_LARGE] - 26.0f, 15.0f };
		m_layout.zoomOut = { right - 24.0f, bottom - 40.0f, 24.0f };
		m_layout.zoomIn = { right - 24.0f, bottom - 102.0f, 24.0f };
	}

	const TouchStickLayout &layout() const { return m_layout; }

	// Returns the control that captured this finger, or NONE when the touch
	// belongs to the game.
	Control fingerDown(uint64_t finger, float x, float y, uint32_t now)
	{
		Control hit = NONE;
		if (m_layout.toggle.contains(x, y, 1.5f))
			hit = TOGGLE;
		else if (shown && m_layout.stick.contains(x, y, 1.15f))
			hit = STICK;
		else if (shown && m_layout.zoomIn.contains(x, y, 1.25f))
			hit = ZOOM_IN;
		else if (shown && m_layout.zoomOut.contains(x, y, 1.25f))
			hit = ZOOM_OUT;

		if (hit == NONE)
			return NONE;

		// A second finger on a control that is already held is swallowed, so it
		// can never turn into an accidental order underneath.
		Capture *slot = freeSlot();
		if (!slot)
			return hit;
		slot->control = held(hit) ? NONE : hit; // before 'used': the slot still has its old control
		slot->used = true;
		slot->finger = finger;
		slot->downTime = now;
		slot->longFired = false;
		if (slot->control == STICK)
			moveKnob(x, y);
		else if (slot->control == ZOOM_IN || slot->control == ZOOM_OUT)
			m_zoomTapUntil[slot->control == ZOOM_IN ? 0 : 1] = now + ZOOM_TAP_MS;
		return hit;
	}

	bool fingerMove(uint64_t finger, float x, float y)
	{
		Capture *slot = find(finger);
		if (!slot)
			return false;
		if (slot->control == STICK)
			moveKnob(x, y);
		return true;
	}

	bool fingerUp(uint64_t finger, bool canceled)
	{
		Capture *slot = find(finger);
		if (!slot)
			return false;
		if (slot->control == STICK)
			m_knobX = m_knobY = 0.0f;
		if (slot->control == TOGGLE && !slot->longFired && !canceled)
		{
			shown = !shown;
			dirty = true;
			if (!shown)
				releaseCameraControls();
		}
		slot->used = false;
		return true;
	}

	// Call every frame. Returns true when holding the toggle changed the size.
	bool update(uint32_t now)
	{
		for (Capture &c : m_captures)
		{
			if (c.used && c.control == TOGGLE && !c.longFired && now - c.downTime >= SIZE_HOLD_MS)
			{
				c.longFired = true;
				size = shown ? (size + 1) % SIZE_COUNT : size;
				shown = true;
				dirty = true;
				return true;
			}
		}
		return false;
	}

	void releaseAll()
	{
		for (Capture &c : m_captures)
			c.used = false;
		m_knobX = m_knobY = 0.0f;
		m_zoomTapUntil[0] = m_zoomTapUntil[1] = 0;
	}

	bool held(Control control) const
	{
		for (const Capture &c : m_captures)
			if (c.used && c.control == control)
				return true;
		return false;
	}

	// Knob offset from the centre, -1..1 on each axis.
	float knobX() const { return m_knobX; }
	float knobY() const { return m_knobY; }

	// Scroll speed, -1..1 per axis: dead zone in the middle, then a gentle curve.
	void scroll(float &sx, float &sy) const
	{
		const float len = sqrtf(m_knobX * m_knobX + m_knobY * m_knobY);
		sx = sy = 0.0f;
		if (len <= DEAD_ZONE)
			return;
		const float t = (len - DEAD_ZONE) / (1.0f - DEAD_ZONE);
		const float speed = t * sqrtf(t);
		sx = m_knobX / len * speed;
		sy = m_knobY / len * speed;
	}

	// +1 zoom in, -1 zoom out. A short tap still zooms for ZOOM_TAP_MS.
	int zoom(uint32_t now) const
	{
		const bool in = held(ZOOM_IN) || (int32_t)(m_zoomTapUntil[0] - now) > 0;
		const bool out = held(ZOOM_OUT) || (int32_t)(m_zoomTapUntil[1] - now) > 0;
		return (in ? 1 : 0) - (out ? 1 : 0);
	}

	static constexpr float KNOB_TRAVEL = 0.75f; // of the stick radius
	static constexpr float DEAD_ZONE = 0.12f;
	static constexpr uint32_t ZOOM_TAP_MS = 150;
	static constexpr uint32_t SIZE_HOLD_MS = 600;

private:
	struct Capture
	{
		bool used = false;
		bool longFired = false;
		uint64_t finger = 0;
		Control control = NONE;
		uint32_t downTime = 0;
	};

	Capture *find(uint64_t finger)
	{
		for (Capture &c : m_captures)
			if (c.used && c.finger == finger)
				return &c;
		return nullptr;
	}

	Capture *freeSlot()
	{
		for (Capture &c : m_captures)
			if (!c.used)
				return &c;
		return nullptr;
	}

	void releaseCameraControls()
	{
		for (Capture &c : m_captures)
			if (c.control != TOGGLE)
				c.control = NONE; // still captured until lifted, but inert
		m_knobX = m_knobY = 0.0f;
		m_zoomTapUntil[0] = m_zoomTapUntil[1] = 0;
	}

	void moveKnob(float x, float y)
	{
		const float travel = m_layout.stick.r * KNOB_TRAVEL;
		m_knobX = (x - m_layout.stick.x) / travel;
		m_knobY = (y - m_layout.stick.y) / travel;
		const float len = sqrtf(m_knobX * m_knobX + m_knobY * m_knobY);
		if (len > 1.0f)
		{
			m_knobX /= len;
			m_knobY /= len;
		}
	}

	TouchStickLayout m_layout = {};
	Capture m_captures[5];
	float m_knobX = 0.0f, m_knobY = 0.0f;
	uint32_t m_zoomTapUntil[2] = { 0, 0 };
};
