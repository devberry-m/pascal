package pascal;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.SystemClock;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;

/** Buttons over the picture for devices without a controller. They go away when a controller is used. */
final class TouchPad extends View {
    /** What to show, as src/ui/android.c says it. */
    static final int NONE = 0, ALL = 1, ONLY_MENU = 2;
    /** Bits after the buttons of SDL_GamepadButton: the triggers. */
    private static final int MAP = 1 << 24, BOOK = 1 << 25;
    private static final int A = 1, B = 1 << 1, X = 1 << 2, Y = 1 << 3, SELECT = 1 << 4, MENU = 1 << 5, START = 1 << 6,
            HEAL = 1 << 7, L = 1 << 9, R = 1 << 10, UP = 1 << 11, DOWN = 1 << 12, LEFT = 1 << 13, RIGHT = 1 << 14;

    private static final class Button {
        final int bit;
        final String name;
        float x, y, w, h;

        Button(int bit, String name) {
            this.bit = bit;
            this.name = name;
        }
    }

    private final Button[] buttons = {
        new Button(A, "A"), new Button(B, "B"), new Button(X, "X"), new Button(Y, "Y"), new Button(L, "L"),
        new Button(R, "R"), new Button(SELECT, "Select"), new Button(START, "Start"), new Button(HEAL, "Heal"),
        new Button(MAP, "Map"), new Button(BOOK, "Database"), new Button(MENU, "Settings")};
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private float unit, crossX, crossY, crossRadius;
    private int shown, held, sent;
    private long pressedAt;
    private final Runnable sender = this::send;

    TouchPad(Context context) {
        super(context);
        fill.setColor(0x60101820);
        line.setColor(0xA0FFFFFF);
        line.setStyle(Paint.Style.STROKE);
        text.setColor(0xD0FFFFFF);
        text.setTextAlign(Paint.Align.CENTER);
    }

    void show(int what) {
        if (shown == what) return;
        shown = what;
        hold(0);
        invalidate();
    }

    private void place(int index, float x, float y, float w, float h) {
        Button b = buttons[index];
        b.x = x;
        b.y = y;
        b.w = w;
        b.h = h;
    }

    /** In the size of a thumb, but never so large that both halves meet. The party's cards below stay free, and so do
     *  the place and the map in the upper corners. */
    @Override
    protected void onSizeChanged(int w, int h, int oldW, int oldH) {
        final float cards = Math.min(w / 2.5f, h * .766f), map = h * .28f; // PlaceParts, PascalUi_Minimap
        unit = Math.min(getResources().getDisplayMetrics().density, Math.min((cards - map) / 189, w / 640f));
        final float u = unit, round = 52 * u, step = 46 * u, edge = 22 * u;
        final float cx = w - edge - step - round / 2, cy = cards - 82 * u;
        place(0, cx, cy + step, round, round);
        place(1, cx + step, cy, round, round);
        place(2, cx - step, cy, round, round);
        place(3, cx, cy - step, round, round);
        place(4, edge + 68 * u, cy - 92 * u, 76 * u, 30 * u);
        place(5, cx, cy - 92 * u, 76 * u, 30 * u);
        place(6, w / 2f - 40 * u, h - 20 * u, 70 * u, 28 * u);
        place(7, w / 2f + 40 * u, h - 20 * u, 70 * u, 28 * u);
        for (int i = 0; i < 4; i++) place(8 + i, w * .527f + (i - 1.5f) * 82 * u, 20 * u, 76 * u, 28 * u);
        crossRadius = 68 * u;
        crossX = edge + crossRadius;
        crossY = cy;
        line.setStrokeWidth(1.5f * u);
    }

    private boolean isShown(Button b) {
        return shown == ALL || shown == ONLY_MENU && b.bit == MENU;
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (shown == NONE) return;
        for (Button b : buttons) {
            if (!isShown(b)) continue;
            final float round = b.h / 2;
            fill.setColor((held & b.bit) != 0 ? 0xA0D01818 : 0x60101820);
            canvas.drawRoundRect(b.x - b.w / 2, b.y - b.h / 2, b.x + b.w / 2, b.y + b.h / 2, round, round, fill);
            canvas.drawRoundRect(b.x - b.w / 2, b.y - b.h / 2, b.x + b.w / 2, b.y + b.h / 2, round, round, line);
            text.setTextSize((b.name.length() > 1 ? 13 : 20) * unit);
            canvas.drawText(shown == ONLY_MENU ? "Close" : b.name, b.x, b.y - (text.ascent() + text.descent()) / 2, text);
        }
        if (shown != ALL) return;
        fill.setColor(0x60101820);
        canvas.drawCircle(crossX, crossY, crossRadius, fill);
        canvas.drawCircle(crossX, crossY, crossRadius, line);
        arrow(canvas, UP, 0, -1);
        arrow(canvas, DOWN, 0, 1);
        arrow(canvas, LEFT, -1, 0);
        arrow(canvas, RIGHT, 1, 0);
    }

    private void arrow(Canvas canvas, int bit, int dx, int dy) {
        final float x = crossX + dx * crossRadius * .62f, y = crossY + dy * crossRadius * .62f, r = 15 * unit;
        android.graphics.Path path = new android.graphics.Path();
        path.moveTo(x + dx * r, y + dy * r);
        path.lineTo(x - dx * r * .5f + dy * r, y - dy * r * .5f + dx * r);
        path.lineTo(x - dx * r * .5f - dy * r, y - dy * r * .5f - dx * r);
        path.close();
        fill.setColor((held & bit) != 0 ? 0xFFD01818 : 0xC0FFFFFF);
        canvas.drawPath(path, fill);
    }

    /** The game walks in four directions, so the cross gives one at a time. */
    private int at(float x, float y) {
        final float reach = 8 * unit, dx = x - crossX, dy = y - crossY, far = dx * dx + dy * dy;
        for (Button b : buttons)
            if (isShown(b) && Math.abs(x - b.x) < b.w / 2 + reach && Math.abs(y - b.y) < b.h / 2 + reach) return b.bit;
        if (shown != ALL || far > crossRadius * crossRadius * 1.5f || far < crossRadius * crossRadius * .04f) return 0;
        if (Math.abs(dx) > Math.abs(dy)) return dx < 0 ? LEFT : RIGHT;
        return dy < 0 ? UP : DOWN;
    }

    private void hold(int now) {
        if (now == held) return;
        if ((now & ~held) != 0) {
            performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY);
            pressedAt = SystemClock.uptimeMillis();
        }
        held = now;
        send();
        invalidate();
    }

    /** The game looks once for every picture, so even the shortest tap has to last for a few. */
    private void send() {
        final int least = 60;
        final long rest = pressedAt + least - SystemClock.uptimeMillis();
        removeCallbacks(sender);
        sent = rest > 0 ? sent | held : held;
        GameActivity.touchButtons(sent);
        if (sent != held) postDelayed(sender, rest);
    }

    @Override
    protected void onDetachedFromWindow() {
        removeCallbacks(sender);
        held = 0;
        if (sent != 0) {
            sent = 0;
            GameActivity.touchButtons(0);
        }
        super.onDetachedFromWindow();
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        final int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            if (shown == NONE) GameActivity.touched();
            // What is not on a button goes on to the picture.
            if (at(event.getX(), event.getY()) == 0) return false;
        }
        int now = 0;
        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL)
            for (int i = 0; i < event.getPointerCount(); i++)
                if (action != MotionEvent.ACTION_POINTER_UP || i != event.getActionIndex())
                    now |= at(event.getX(i), event.getY(i));
        hold(now);
        return true;
    }
}
