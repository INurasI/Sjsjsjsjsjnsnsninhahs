package com.minininjas.android;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.MotionEvent;
import android.view.View;

/**
 * On-screen gamepad and FPS readout.
 *
 * <p>Draws the Xbox 360 layout a player already knows — left stick, right stick,
 * D-pad, A/B/X/Y on the right, shoulders and triggers, start/back — and streams
 * the whole pad state to the native side on every touch event. The SDK's SDL
 * input driver already has a synthetic touch controller, so from the game's
 * point of view this is an ordinary wired pad.
 *
 * <p>Three decisions worth knowing:
 *
 * <ul>
 *   <li>The layout is computed from <em>sizes</em>, never from absolute pixels,
 *       so the same code produces a usable pad on a 5" phone and a 13" tablet.
 *       Everything scales off {@code min(width, height)}.
 *   <li>A pointer is captured by the control it went down on and keeps driving
 *       that control until it lifts, even if the finger slides outside it. That
 *       is how a physical stick behaves; releasing because a thumb drifted a few
 *       pixels off the circle would be maddening.
 *   <li>Buttons are hit-tested on the drawn circle but given a larger touch
 *       radius, because a finger covers more than it sees.
 * </ul>
 *
 * <p>This view covers the whole screen but is click-through wherever there is no
 * control, so camera drag and tap gestures still reach SDL.
 */
final class TouchControlsView extends View {

    /** XInput button bits, mirroring native/src/minininjas_gamepad.h. */
    private static final int BTN_DPAD_UP = 0x0001;
    private static final int BTN_DPAD_DOWN = 0x0002;
    private static final int BTN_DPAD_LEFT = 0x0004;
    private static final int BTN_DPAD_RIGHT = 0x0008;
    private static final int BTN_START = 0x0010;
    private static final int BTN_BACK = 0x0020;
    private static final int BTN_LEFT_THUMB = 0x0040;
    private static final int BTN_RIGHT_THUMB = 0x0080;
    private static final int BTN_LEFT_SHOULDER = 0x0100;
    private static final int BTN_RIGHT_SHOULDER = 0x0200;
    private static final int BTN_A = 0x1000;
    private static final int BTN_B = 0x2000;
    private static final int BTN_X = 0x4000;
    private static final int BTN_Y = 0x8000;

    private static final int MAX_STICK = 32767;
    private static final int MAX_TRIGGER = 255;

    /** Fraction of the short screen edge that one control occupies. */
    private static final float STICK_RADIUS_FRACTION = 0.105f;
    private static final float BUTTON_RADIUS_FRACTION = 0.048f;
    private static final float DPAD_RADIUS_FRACTION = 0.088f;
    private static final float SHOULDER_HEIGHT_FRACTION = 0.042f;

    // --- State -------------------------------------------------------------

    private int mButtons;
    private int mLeftTrigger;
    private int mRightTrigger;

    private float mLeftStickX;   // -1..1
    private float mLeftStickY;
    private float mRightStickX;
    private float mRightStickY;

    /** Which control each active pointer is driving, by pointer id. */
    private final java.util.HashMap<Integer, Integer> mOwners = new java.util.HashMap<>();

    private int mLeftStickPointer = -1;
    private int mRightStickPointer = -1;

    private String[] mButtonLabels;   // index -> label, for hit-testing
    private int[] mButtonBits;

    private boolean mShowFps = true;
    private long mLastFpsSampleNs;

    // The in-game menu. It holds the two settings that can change while the
    // game runs: the frame rate limit and the counter. The rest of the
    // settings need a restart and live in the launcher's settings screen.
    private boolean mMenuOpen = false;
    private int mMenuLimitIndex = 0;
    private final RectF mMenuButton = new RectF();
    private final RectF mMenuPanel = new RectF();
    private final RectF mMenuRowFps = new RectF();
    private final RectF mMenuRowLimit = new RectF();
    private final RectF mMenuRowClose = new RectF();
    private int mLastFpsX10;
    private long mFramesAtSample;
    private float mSmoothedFps = -1f;

    // --- Geometry, recomputed on size change -------------------------------

    private float mCx, mCy;          // screen centre, for the two stick halves
    private float mStickRadius;
    private float mButtonRadius;
    private float mDpadRadius;
    private float mShoulderHeight;

    private final RectF mLeftStickBase = new RectF();
    private final RectF mRightStickBase = new RectF();
    private final RectF mDpad = new RectF();
    private final RectF mLeftShoulder = new RectF();
    private final RectF mRightShoulder = new RectF();
    private final RectF mTriggerLeft = new RectF();
    private final RectF mTriggerRight = new RectF();
    private final RectF mStartButton = new RectF();
    private final RectF mBackButton = new RectF();
    private final RectF[] mFaceButtons = new RectF[4];

    // --- Paints ------------------------------------------------------------

    private final Paint mFill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mStroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mText = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint mFpsBg = new Paint(Paint.ANTI_ALIAS_FLAG);

    TouchControlsView(Context context) {
        super(context);
        setFocusable(false);
        setClickable(false);

        mStroke.setStyle(Paint.Style.STROKE);
        mStroke.setStrokeWidth(dp(2f));
        mStroke.setColor(Color.argb(150, 255, 255, 255));

        mText.setColor(Color.argb(210, 255, 255, 255));
        mText.setTextAlign(Paint.Align.CENTER);
        mText.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));

        mFpsBg.setColor(Color.argb(110, 0, 0, 0));

        mButtonLabels = new String[]{"A", "B", "X", "Y"};
        mButtonBits = new int[]{BTN_A, BTN_B, BTN_X, BTN_Y};
        for (int i = 0; i < 4; i++) {
            mFaceButtons[i] = new RectF();
        }
    }

    private float dp(float v) {
        return v * getResources().getDisplayMetrics().density;
    }

    void setShowFps(boolean show) {
        mShowFps = show;
        invalidate();
    }

    /** Puts the menu's frame rate row on the value that is in effect. */
    void setFpsLimit(int limit) {
        mMenuLimitIndex = limit == 30 ? 1 : (limit == 60 ? 2 : 0);
    }

    /**
     * Opens or closes the menu.
     *
     * <p>Returns true when the menu is now open. The hardware back button
     * uses this: the first press opens the menu, the next one leaves the
     * game. A game that closes on the first accidental press is a game the
     * player stops trusting.
     */
    boolean toggleMenu() {
        if (getVisibility() != View.VISIBLE) {
            return false;
        }
        mMenuOpen = !mMenuOpen;
        invalidate();
        return mMenuOpen;
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        layout(w, h);
    }

    private void layout(int w, int h) {
        final float unit = Math.min(w, h);
        mStickRadius = unit * STICK_RADIUS_FRACTION;
        mButtonRadius = unit * BUTTON_RADIUS_FRACTION;
        mDpadRadius = unit * DPAD_RADIUS_FRACTION;
        mShoulderHeight = unit * SHOULDER_HEIGHT_FRACTION;
        mCx = w / 2f;
        mCy = h / 2f;

        // Sticks sit in the lower half, the way a controller falls under the
        // thumbs. Inset from the edge so neither the stick nor a thumb resting
        // on it hangs off the glass; the right stick is pulled in far enough for
        // the face buttons to fit above it on the same side.
        final float edge = mStickRadius * 1.15f;
        final float stickY = h - mStickRadius * 1.7f;

        mLeftStickBase.set(edge, stickY - mStickRadius,
                edge + mStickRadius * 2f, stickY + mStickRadius);
        mRightStickBase.set(w - edge - mStickRadius * 2f, stickY - mStickRadius,
                w - edge, stickY + mStickRadius);

        // D-pad: a cross under the left thumb, to the right of the left stick and
        // clear of it, so the two never overlap however narrow the screen is.
        final float dpadX = mLeftStickBase.right + mDpadRadius * 1.25f;
        final float dpadY = stickY;
        mDpad.set(dpadX - mDpadRadius, dpadY - mDpadRadius,
                dpadX + mDpadRadius, dpadY + mDpadRadius);

        // Face buttons: a diamond above the right stick. The centre has to be a
        // full button plus gap from the edge, or the rightmost button (B) leaves
        // the screen -- which it did before this was checked.
        final float gap = mButtonRadius * 1.28f;
        final float faceX = w - gap - mButtonRadius * 1.1f;
        final float faceY = mRightStickBase.top - gap - mButtonRadius * 1.1f;
        mFaceButtons[0].set(faceX - mButtonRadius, faceY + gap - mButtonRadius,
                faceX + mButtonRadius, faceY + gap + mButtonRadius);   // A, bottom
        mFaceButtons[1].set(faceX + gap - mButtonRadius, faceY - mButtonRadius,
                faceX + gap + mButtonRadius, faceY + mButtonRadius);   // B, right
        mFaceButtons[2].set(faceX - gap - mButtonRadius, faceY - mButtonRadius,
                faceX - gap + mButtonRadius, faceY + mButtonRadius);   // X, left
        mFaceButtons[3].set(faceX - mButtonRadius, faceY - gap - mButtonRadius,
                faceX + mButtonRadius, faceY - gap + mButtonRadius);   // Y, top

        // Shoulders: long bars at the top corners, triggers above them.
        final float shoulderInset = unit * 0.03f;
        mLeftShoulder.set(shoulderInset, shoulderInset,
                shoulderInset + unit * 0.17f, shoulderInset + mShoulderHeight);
        mRightShoulder.set(w - shoulderInset - unit * 0.17f, shoulderInset,
                w - shoulderInset, shoulderInset + mShoulderHeight);
        mTriggerLeft.set(mLeftShoulder.left, mLeftShoulder.top - mShoulderHeight - dp(4f),
                mLeftShoulder.right, mLeftShoulder.top - dp(4f));
        mTriggerRight.set(mRightShoulder.left, mRightShoulder.top - mShoulderHeight - dp(4f),
                mRightShoulder.right, mRightShoulder.top - dp(4f));

        // The menu button: top right, below the right shoulder, so it cannot
        // be hit by accident while the right thumb plays.
        final float menuSize = unit * 0.075f;
        final float menuTop = shoulderInset + mShoulderHeight + dp(10f);
        mMenuButton.set(w - shoulderInset - menuSize, menuTop, w - shoulderInset,
                menuTop + menuSize);

        // The menu panel: centred, three rows.
        final float panelW = unit * 0.38f;
        final float rowH = unit * 0.08f;
        final float panelH = rowH * 3f;
        final float panelLeft = (w - panelW) / 2f;
        final float panelTop = (h - panelH) / 2f;
        mMenuPanel.set(panelLeft, panelTop, panelLeft + panelW, panelTop + panelH);
        mMenuRowFps.set(panelLeft, panelTop, panelLeft + panelW, panelTop + rowH);
        mMenuRowLimit.set(panelLeft, panelTop + rowH, panelLeft + panelW, panelTop + rowH * 2f);
        mMenuRowClose.set(panelLeft, panelTop + rowH * 2f, panelLeft + panelW, panelTop + panelH);

        // Start/back live in the middle, out of the way of the sticks.
        final float navW = unit * 0.07f;
        final float navH = unit * 0.035f;
        mBackButton.set(mCx - navW - dp(6f), h - navH - dp(6f),
                mCx - dp(6f), h - dp(6f));
        mStartButton.set(mCx + dp(6f), h - navH - dp(6f),
                mCx + navW + dp(6f), h - dp(6f));
    }

    // --- Drawing -----------------------------------------------------------

    @Override
    protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);

        drawStick(canvas, mLeftStickBase, mLeftStickX, mLeftStickY);
        drawStick(canvas, mRightStickBase, mRightStickX, mRightStickY);

        drawDpad(canvas);

        for (int i = 0; i < 4; i++) {
            final boolean pressed = (mButtons & mButtonBits[i]) != 0;
            drawRoundButton(canvas, mFaceButtons[i], mButtonLabels[i], pressed);
        }

        drawBar(canvas, mLeftShoulder, "LB", (mButtons & BTN_LEFT_SHOULDER) != 0);
        drawBar(canvas, mRightShoulder, "RB", (mButtons & BTN_RIGHT_SHOULDER) != 0);
        drawBar(canvas, mTriggerLeft, "LT", mLeftTrigger > 0);
        drawBar(canvas, mTriggerRight, "RT", mRightTrigger > 0);
        drawBar(canvas, mBackButton, "BACK", (mButtons & BTN_BACK) != 0);
        drawBar(canvas, mStartButton, "START", (mButtons & BTN_START) != 0);

        if (mShowFps) {
            drawFps(canvas);
        }

        drawMenu(canvas);
    }

    /**
     * Draws the menu button, and the menu itself when it is open.
     *
     * <p>The menu is drawn here rather than in ImGui because ImGui's windows
     * cannot be operated on this port: the SDK's SDL input driver does not
     * forward finger events to the window's touch listeners, so an ImGui
     * button would be visible and dead. The Java layer owns the touches, so
     * the menu belongs here.
     */
    private void drawMenu(Canvas canvas) {
        mFill.setColor(Color.argb(70, 255, 255, 255));
        canvas.drawRoundRect(mMenuButton, dp(6f), dp(6f), mFill);
        canvas.drawRoundRect(mMenuButton, dp(6f), dp(6f), mStroke);
        mText.setTextSize(mMenuButton.height() * 0.38f);
        mText.setTextAlign(Paint.Align.CENTER);
        mText.setColor(Color.argb(210, 255, 255, 255));
        canvas.drawText("MENU", mMenuButton.centerX(),
                mMenuButton.centerY() + mMenuButton.height() * 0.14f, mText);

        if (!mMenuOpen) {
            return;
        }

        mFill.setColor(Color.argb(210, 10, 10, 10));
        canvas.drawRoundRect(mMenuPanel, dp(10f), dp(10f), mFill);
        canvas.drawRoundRect(mMenuPanel, dp(10f), dp(10f), mStroke);

        mText.setTextSize(mMenuPanel.height() * 0.16f);
        mText.setTextAlign(Paint.Align.LEFT);
        mText.setColor(Color.argb(235, 255, 255, 255));

        final String fpsLabel = mShowFps ? "FPS counter: ON" : "FPS counter: OFF";
        canvas.drawText(fpsLabel, mMenuPanel.left + dp(12f),
                mMenuRowFps.centerY() + mText.getTextSize() * 0.36f, mText);

        final String[] limits = {"Unlimited", "30 FPS", "60 FPS"};
        final String limitLabel = "Frame rate: " + limits[mMenuLimitIndex];
        canvas.drawText(limitLabel, mMenuPanel.left + dp(12f),
                mMenuRowLimit.centerY() + mText.getTextSize() * 0.36f, mText);

        mText.setTextAlign(Paint.Align.CENTER);
        canvas.drawText("Close", mMenuPanel.centerX(),
                mMenuRowClose.centerY() + mText.getTextSize() * 0.36f, mText);
    }

    private void drawStick(Canvas canvas, RectF base, float nx, float ny) {
        mFill.setColor(Color.argb(60, 255, 255, 255));
        canvas.drawOval(base, mFill);
        canvas.drawOval(base, mStroke);

        final float r = base.width() / 2f;
        final float knobR = r * 0.42f;
        final float knobX = base.centerX() + nx * (r - knobR);
        final float knobY = base.centerY() - ny * (r - knobR);

        mFill.setColor(Color.argb(170, 255, 255, 255));
        canvas.drawCircle(knobX, knobY, knobR, mFill);
    }

    private void drawDpad(Canvas canvas) {
        final float armW = mDpad.width() * 0.33f;
        final float armH = mDpad.height() * 0.33f;
        final float cx = mDpad.centerX();
        final float cy = mDpad.centerY();

        mFill.setColor(Color.argb(70, 255, 255, 255));
        canvas.drawRoundRect(new RectF(cx - armW, mDpad.top + 4f, cx + armW, mDpad.bottom - 4f),
                armW * 0.4f, armW * 0.4f, mFill);
        canvas.drawRoundRect(new RectF(mDpad.left + 4f, cy - armH, mDpad.right - 4f, cy + armH),
                armH * 0.4f, armH * 0.4f, mFill);

        // Highlight whichever direction is held.
        final int[][] dirs = {
                {BTN_DPAD_UP, 0, -1}, {BTN_DPAD_DOWN, 0, 1},
                {BTN_DPAD_LEFT, -1, 0}, {BTN_DPAD_RIGHT, 1, 0}};
        for (int[] d : dirs) {
            if ((mButtons & d[0]) == 0) {
                continue;
            }
            mFill.setColor(Color.argb(190, 255, 255, 255));
            final float hx = cx + d[1] * (mDpad.width() * 0.33f);
            final float hy = cy + d[2] * (mDpad.height() * 0.33f);
            canvas.drawCircle(hx, hy, armW * 0.55f, mFill);
        }
    }

    private void drawRoundButton(Canvas canvas, RectF r, String label, boolean pressed) {
        mFill.setColor(pressed ? Color.argb(200, 120, 200, 255) : Color.argb(70, 255, 255, 255));
        canvas.drawCircle(r.centerX(), r.centerY(), r.width() / 2f, mFill);
        canvas.drawCircle(r.centerX(), r.centerY(), r.width() / 2f, mStroke);

        mText.setTextSize(r.width() * 0.62f);
        canvas.drawText(label, r.centerX(), r.centerY() + r.width() * 0.21f, mText);
    }

    private void drawBar(Canvas canvas, RectF r, String label, boolean pressed) {
        mFill.setColor(pressed ? Color.argb(200, 120, 200, 255) : Color.argb(60, 255, 255, 255));
        canvas.drawRoundRect(r, dp(6f), dp(6f), mFill);
        canvas.drawRoundRect(r, dp(6f), dp(6f), mStroke);

        mText.setTextSize(Math.min(r.height() * 0.55f, r.width() * 0.2f));
        canvas.drawText(label, r.centerX(), r.centerY() + mText.getTextSize() * 0.35f, mText);
    }

    private void drawFps(Canvas canvas) {
        // Read the guest frame counter, not the repaint rate: those differ
        // whenever the UI is smoother than the game, which is the common case.
        final long now = System.nanoTime();
        if (mLastFpsSampleNs == 0) {
            mLastFpsSampleNs = now;
            mFramesAtSample = MiniNinjasNative.frameCount();
            return;
        }
        final long elapsed = now - mLastFpsSampleNs;
        if (elapsed >= 400_000_000L) {
            final long frames = MiniNinjasNative.frameCount();
            final long delta = frames - mFramesAtSample;
            final float fps = delta * 1_000_000_000f / elapsed;
            mSmoothedFps = mSmoothedFps < 0 ? fps : mSmoothedFps * 0.7f + fps * 0.3f;
            mFramesAtSample = frames;
            mLastFpsSampleNs = now;
            mLastFpsX10 = MiniNinjasNative.lastFrameMsX10();
            invalidate();
        }
        if (mSmoothedFps < 0) {
            return;
        }

        final String label = String.format(java.util.Locale.US, "%.0f FPS  %.1f ms",
                mSmoothedFps, mLastFpsX10 / 10.0);

        mText.setTextSize(dp(13f));
        mText.setTextAlign(Paint.Align.LEFT);
        final float pad = dp(6f);
        final float textW = mText.measureText(label);
        final float textH = mText.getTextSize();
        final float top = dp(52f);   // below the shoulders

        canvas.drawRoundRect(new RectF(dp(8f), top - pad, dp(8f) + textW + pad * 2,
                top + textH + pad), dp(5f), dp(5f), mFpsBg);

        mText.setColor(mSmoothedFps >= 29f ? Color.rgb(120, 255, 120)
                : mSmoothedFps >= 20f ? Color.rgb(255, 215, 80)
                : Color.rgb(255, 120, 110));
        canvas.drawText(label, dp(8f) + pad, top + textH, mText);
        mText.setTextAlign(Paint.Align.CENTER);
        mText.setColor(Color.argb(210, 255, 255, 255));
    }

    // --- Touch -------------------------------------------------------------

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        final int action = event.getActionMasked();

        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN: {
                final int index = event.getActionIndex();
                final int id = event.getPointerId(index);
                final int control = hitTest(event.getX(index), event.getY(index));
                if (control == 0) {
                    // Not on a control: let SDL have it (camera drag, tap).
                    return false;
                }
                mOwners.put(id, control);
                applyControl(control, id, event.getX(index), event.getY(index), true);
                break;
            }
            case MotionEvent.ACTION_MOVE: {
                for (int i = 0; i < event.getPointerCount(); i++) {
                    final int id = event.getPointerId(i);
                    final Integer control = mOwners.get(id);
                    if (control != null) {
                        applyControl(control, id, event.getX(i), event.getY(i), true);
                    }
                }
                break;
            }
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                final int index = event.getActionIndex();
                final int id = event.getPointerId(index);
                final Integer control = mOwners.remove(id);
                if (control != null) {
                    applyControl(control, id, event.getX(index), event.getY(index), false);
                }
                break;
            }
            case MotionEvent.ACTION_CANCEL: {
                mOwners.clear();
                mLeftStickPointer = -1;
                mRightStickPointer = -1;
                mButtons = 0;
                mLeftTrigger = 0;
                mRightTrigger = 0;
                mLeftStickX = mLeftStickY = mRightStickX = mRightStickY = 0f;
                pushState();
                break;
            }
            default:
                break;
        }

        invalidate();
        return true;
    }

    /** Returns the control id under a point, or 0 for "nothing here". */
    private int hitTest(float x, float y) {
        // The open menu takes every touch in its own rows; everything else
        // falls through to the game controls behind it.
        if (mMenuOpen) {
            if (mMenuRowFps.contains(x, y)) {
                return Control.MENU_FPS;
            }
            if (mMenuRowLimit.contains(x, y)) {
                return Control.MENU_LIMIT;
            }
            if (mMenuRowClose.contains(x, y)) {
                return Control.MENU_CLOSE;
            }
        } else if (mMenuButton.contains(x, y)) {
            return Control.MENU;
        }
        if (distance(x, y, mLeftStickBase.centerX(), mLeftStickBase.centerY()) <= mStickRadius * 1.6f) {
            return Control.LEFT_STICK;
        }
        if (distance(x, y, mRightStickBase.centerX(), mRightStickBase.centerY()) <= mStickRadius * 1.6f) {
            return Control.RIGHT_STICK;
        }
        // Touch radius is a little larger than what is drawn, because a finger
        // is wider than the mark it aims at.
        for (int i = 0; i < 4; i++) {
            if (distance(x, y, mFaceButtons[i].centerX(), mFaceButtons[i].centerY())
                    <= mButtonRadius * 1.35f) {
                return Control.FACE + i;
            }
        }
        final float dpadArm = mDpadRadius * 0.5f;
        if (distance(x, y, mDpad.centerX(), mDpad.centerY()) <= mDpadRadius * 1.1f) {
            final float dx = x - mDpad.centerX();
            final float dy = y - mDpad.centerY();
            if (Math.abs(dx) > Math.abs(dy)) {
                return dx > 0 ? Control.DPAD_RIGHT : Control.DPAD_LEFT;
            }
            return dy > 0 ? Control.DPAD_DOWN : Control.DPAD_UP;
        }
        if (mLeftShoulder.contains(x, y)) return Control.LB;
        if (mRightShoulder.contains(x, y)) return Control.RB;
        if (mTriggerLeft.contains(x, y)) return Control.LT;
        if (mTriggerRight.contains(x, y)) return Control.RT;
        if (mBackButton.contains(x, y)) return Control.BACK;
        if (mStartButton.contains(x, y)) return Control.START;
        return 0;
    }

    private void applyControl(int control, int pointerId, float x, float y, boolean active) {
        switch (control) {
            case Control.LEFT_STICK:
                if (active) {
                    mLeftStickPointer = pointerId;
                    setStick(mLeftStickBase, x, y, true);
                } else if (mLeftStickPointer == pointerId) {
                    mLeftStickPointer = -1;
                    mLeftStickX = mLeftStickY = 0f;
                }
                break;
            case Control.RIGHT_STICK:
                if (active) {
                    mRightStickPointer = pointerId;
                    setStick(mRightStickBase, x, y, false);
                } else if (mRightStickPointer == pointerId) {
                    mRightStickPointer = -1;
                    mRightStickX = mRightStickY = 0f;
                }
                break;
            case Control.FACE:
                setBit(BTN_A, active);
                break;
            case Control.FACE + 1:
                setBit(BTN_B, active);
                break;
            case Control.FACE + 2:
                setBit(BTN_X, active);
                break;
            case Control.FACE + 3:
                setBit(BTN_Y, active);
                break;
            case Control.DPAD_UP:
                setBit(BTN_DPAD_UP, active);
                break;
            case Control.DPAD_DOWN:
                setBit(BTN_DPAD_DOWN, active);
                break;
            case Control.DPAD_LEFT:
                setBit(BTN_DPAD_LEFT, active);
                break;
            case Control.DPAD_RIGHT:
                setBit(BTN_DPAD_RIGHT, active);
                break;
            case Control.LB:
                setBit(BTN_LEFT_SHOULDER, active);
                break;
            case Control.RB:
                setBit(BTN_RIGHT_SHOULDER, active);
                break;
            case Control.LT:
                mLeftTrigger = active ? MAX_TRIGGER : 0;
                break;
            case Control.RT:
                mRightTrigger = active ? MAX_TRIGGER : 0;
                break;
            case Control.BACK:
                setBit(BTN_BACK, active);
                break;
            case Control.START:
                setBit(BTN_START, active);
                break;
            case Control.MENU:
                // The button opens the menu on release, so a tap that starts
                // outside it does not open it.
                if (!active) {
                    mMenuOpen = true;
                }
                return;
            case Control.MENU_FPS:
                if (!active) {
                    mShowFps = !mShowFps;
                    MiniNinjasNative.setFpsCounterVisible(mShowFps);
                    Settings.fpsCounter = mShowFps;
                    Settings.save(getContext());
                }
                return;
            case Control.MENU_LIMIT:
                if (!active) {
                    mMenuLimitIndex = (mMenuLimitIndex + 1) % 3;
                    final int[] limits = {0, 30, 60};
                    final int limit = limits[mMenuLimitIndex];
                    MiniNinjasNative.setFpsLimit(limit);
                    Settings.fpsLimit = limit;
                    Settings.save(getContext());
                }
                return;
            case Control.MENU_CLOSE:
                if (!active) {
                    mMenuOpen = false;
                }
                return;
            default:
                break;
        }
        pushState();
    }

    private void setStick(RectF base, float x, float y, boolean left) {
        final float r = base.width() / 2f;
        float nx = (x - base.centerX()) / r;
        float ny = -(y - base.centerY()) / r;

        final float len = (float) Math.hypot(nx, ny);
        if (len > 1f) {
            nx /= len;
            ny /= len;
        }
        // A small deadzone stops thumb tremor from making the ninja drift.
        final float dead = 0.12f;
        if (len < dead) {
            nx = ny = 0f;
        } else {
            final float scale = (len - dead) / (1f - dead) / len;
            nx *= scale;
            ny *= scale;
        }

        if (left) {
            mLeftStickX = nx;
            mLeftStickY = ny;
        } else {
            mRightStickX = nx;
            mRightStickY = ny;
        }
    }

    private void setBit(int bit, boolean on) {
        if (on) {
            mButtons |= bit;
        } else {
            mButtons &= ~bit;
        }
    }

    private void pushState() {
        MiniNinjasNative.setTouchPadState(
                mButtons,
                Math.round(mLeftStickX * MAX_STICK),
                Math.round(mLeftStickY * MAX_STICK),
                Math.round(mRightStickX * MAX_STICK),
                Math.round(mRightStickY * MAX_STICK),
                mLeftTrigger,
                mRightTrigger);
    }

    private static float distance(float x1, float y1, float x2, float y2) {
        return (float) Math.hypot(x1 - x2, y1 - y2);
    }

    private static final class Control {
        static final int LEFT_STICK = 1;
        static final int RIGHT_STICK = 2;
        static final int FACE = 10;
        static final int DPAD_UP = 20;
        static final int DPAD_DOWN = 21;
        static final int DPAD_LEFT = 22;
        static final int DPAD_RIGHT = 23;
        static final int LB = 30;
        static final int RB = 31;
        static final int LT = 32;
        static final int RT = 33;
        static final int BACK = 40;
        static final int START = 41;
        // The in-game menu and its rows.
        static final int MENU = 50;
        static final int MENU_FPS = 51;
        static final int MENU_LIMIT = 52;
        static final int MENU_CLOSE = 53;
    }
}
