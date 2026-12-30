package io.snesrecomp.menu;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * The first screen shared by our ports (snesrecomp docs/APP_MENU.md): the title, one big button, and
 * sections of rows that each show what is in use. The port adds the rows and does the work;
 * nothing here knows a game. Held sideways, the rows stand beside the button.
 *
 * Works by touch and with a controller: whatever has the focus gets a bright edge.
 */
public class LauncherPage extends ScrollView {
    /** How a row's value reads: nothing special, fine, needs a look, or something to add. */
    public enum Tone { PLAIN, GOOD, OLD, ADD }

    public enum Icon { LANGUAGE, PATCH, MUSIC, MAP, PERSON, PLACE, SAVE, TOOLS }

    private static final int BACK = Color.rgb(16, 20, 34), CARD = Color.rgb(26, 32, 51), LINE = Color.rgb(38, 44, 66),
            TEXT = Color.rgb(220, 224, 235), DIM = Color.rgb(160, 166, 185), GOOD = Color.rgb(126, 211, 133), OLD = Color.rgb(255, 138, 101);
    private static final int WIDE_AT = 600;   // dp: from here on, two columns when wider than high

    private final int accent;
    private final LinearLayout both, left, right;
    private final TextView version, message, playText;
    private final LinearLayout play;
    private boolean focused;

    public LauncherPage(Activity activity, String title, String versionName, int accent) {
        super(activity);
        this.accent = accent;
        setBackgroundColor(BACK);
        setFillViewport(true);
        setFitsSystemWindows(true);   // Android 15 draws under the system bars
        both = new LinearLayout(activity);
        both.setGravity(Gravity.CENTER_HORIZONTAL);
        left = column(activity);
        right = column(activity);
        both.addView(left);
        both.addView(right);
        addView(both, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        TextView name = text(activity, title, 30, accent);
        name.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
        name.setPadding(dp(8), 0, dp(8), 0);
        left.addView(name);
        version = text(activity, "Version " + versionName, 14, DIM);
        version.setPadding(dp(8), dp(2), dp(8), 0);
        left.addView(version);
        message = text(activity, "", 15, TEXT);
        message.setPadding(dp(8), dp(14), dp(8), 0);
        message.setVisibility(GONE);
        message.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        left.addView(message);

        play = new LinearLayout(activity);
        play.setGravity(Gravity.CENTER);
        play.setMinimumHeight(dp(72));
        play.setPadding(dp(16), dp(8), dp(16), dp(8));
        ImageView arrow = new ImageView(activity);
        arrow.setImageDrawable(new Drawing(null, BACK));
        play.addView(arrow, new LinearLayout.LayoutParams(dp(26), dp(26)));
        playText = text(activity, "", 22, BACK);
        playText.setTypeface(Typeface.DEFAULT_BOLD);
        playText.setPadding(dp(12), 0, 0, 0);
        play.addView(playText);
        play.setBackground(states(accent, lighter(accent), 14, Color.WHITE));
        play.setFocusable(true);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
        p.topMargin = dp(20);
        left.addView(play, p);
        arrange(getResources().getConfiguration());
    }

    /** The big button. */
    public void main(String text, boolean enabled, Runnable click) {
        playText.setText(text);
        play.setOnClickListener(v -> click.run());
        play.setEnabled(enabled);
        play.setClickable(enabled);
        play.setAlpha(enabled ? 1 : .4f);
        if (!focused) { focused = true; play.requestFocus(); }   // once: later it would take the focus from the row in use
    }

    /** A line over the button, for what just happened or needs doing. Empty: no line. */
    public void say(String text) {
        boolean something = text != null && !text.isEmpty();
        message.setText(something ? text : "");
        message.setVisibility(something ? VISIBLE : GONE);
        if (something) post(() -> { if (message.getTop() < getScrollY()) smoothScrollTo(0, 0); });
    }

    public String said() { return message.getText().toString(); }

    public Section section(String heading) { return new Section(getContext(), right, heading); }

    /** A list of things to do, over the page. */
    public Sheet sheet(String title, String text) { return new Sheet(title, text); }

    /** Rows on one card. */
    public final class Section {
        private final TextView heading;
        private final LinearLayout card;

        private Section(Context c, LinearLayout into, String name) {
            heading = text(c, name, 13, DIM);
            heading.setPadding(dp(16), dp(4), dp(16), dp(7));
            if (name.isEmpty()) heading.setVisibility(GONE);
            into.addView(heading);
            card = new LinearLayout(c);
            card.setOrientation(LinearLayout.VERTICAL);
            card.setBackground(round(CARD, 14, 0));
            card.setClipToOutline(true);
            LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT);
            p.bottomMargin = dp(16);
            into.addView(card, p);
        }

        public Row row(Icon icon, String name, Runnable click) {
            Row r = new Row(card.getContext(), icon, name, click);
            card.addView(r.view);
            r.card = card;
            lines(card);
            return r;
        }
    }

    /** One line: what it is on the left, what is in use on the right. */
    public final class Row {
        private final LinearLayout view;
        private final TextView value;
        private LinearLayout card;
        private boolean busy;

        private Row(Context c, Icon icon, String name, Runnable click) {
            view = new LinearLayout(c);
            view.setGravity(Gravity.CENTER_VERTICAL);
            view.setMinimumHeight(dp(54));
            view.setPadding(dp(16), dp(8), dp(16), dp(8));
            if (icon != null) {
                ImageView i = new ImageView(c);
                i.setImageDrawable(new Drawing(icon, accent));
                LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(dp(22), dp(22));
                p.rightMargin = dp(12);
                view.addView(i, p);
            }
            TextView label = text(c, name, 16, TEXT);
            view.addView(label, new LinearLayout.LayoutParams(0, LayoutParams.WRAP_CONTENT, 1));
            value = text(c, "", 14, DIM);
            value.setGravity(Gravity.END);
            value.setMaxLines(2);
            value.setEllipsize(TextUtils.TruncateAt.END);
            value.setMaxWidth(dp(180));
            value.setPadding(dp(12), 0, 0, 0);
            view.addView(value);
            TextView more = text(c, "\u203a", 18, DIM);
            more.setPadding(dp(10), 0, 0, dp(2));
            more.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            view.addView(more);
            view.setFocusable(true);
            view.setOnClickListener(v -> click.run());
        }

        public Row set(String text, Tone tone) {
            if (!busy) show(text, tone);
            return this;
        }

        private void show(String text, Tone tone) {
            value.setText(tone == Tone.GOOD ? "\u2713 " + text : text);
            value.setTextColor(tone == Tone.GOOD ? LauncherPage.GOOD : tone == Tone.OLD ? LauncherPage.OLD : tone == Tone.ADD ? accent : DIM);
        }

        public void show(boolean on) {
            view.setVisibility(on ? VISIBLE : GONE);
            lines(card);
        }

        /** Work is going on: shows this text and takes no taps, whatever is set meanwhile. Null: done. */
        public void busy(String text) {
            busy = text != null;
            if (busy) show(text, Tone.PLAIN);
            view.setEnabled(!busy);
            view.setAlpha(busy ? .5f : 1);
        }
    }

    /** A panel with rows of its own; a tap on one closes it first. */
    public final class Sheet {
        private final Dialog dialog = new Dialog(getContext());
        private final LinearLayout column = new LinearLayout(getContext());
        private final Section rows;

        private Sheet(String title, String text) {
            dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
            column.setOrientation(LinearLayout.VERTICAL);
            column.setPadding(dp(16), dp(20), dp(16), dp(4));
            TextView t = text(getContext(), title, 20, accent);
            t.setPadding(dp(8), 0, dp(8), dp(text == null ? 14 : 6));
            column.addView(t);
            if (text != null) {
                TextView m = text(getContext(), text, 14, DIM);
                m.setPadding(dp(8), 0, dp(8), dp(14));
                column.addView(m);
            }
            rows = new Section(getContext(), column, "");
        }

        public Sheet row(Icon icon, String name, String value, Runnable click) {
            rows.row(icon, name, () -> { dialog.dismiss(); click.run(); }).set(value, Tone.PLAIN);
            return this;
        }

        public Dialog show() {
            rows.row(null, "Close", dialog::dismiss).view.getChildAt(2).setVisibility(INVISIBLE);
            ScrollView s = new ScrollView(getContext());
            s.addView(column);
            s.setBackground(round(BACK, 18, LINE));
            dialog.setContentView(s);
            Window w = dialog.getWindow();
            if (w != null) {
                w.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
                w.setLayout(Math.min(dp(420), getResources().getDisplayMetrics().widthPixels - dp(24)), LayoutParams.WRAP_CONTENT);
            }
            dialog.show();
            return dialog;
        }
    }

    // ---- layout ----

    @Override protected void onConfigurationChanged(Configuration c) {
        super.onConfigurationChanged(c);
        arrange(c);
    }

    /** One column, or two when the screen is held sideways. */
    private void arrange(Configuration c) {
        boolean wide = c.screenWidthDp >= WIDE_AT && c.screenWidthDp > c.screenHeightDp;
        both.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        int side = dp(16), most = dp(wide ? 460 : 520), room = dp(c.screenWidthDp);
        int one = Math.min(most, wide ? (room - side * 2 - dp(24)) / 2 : room - side * 2);
        LinearLayout.LayoutParams l = new LinearLayout.LayoutParams(one, LayoutParams.WRAP_CONTENT), r = new LinearLayout.LayoutParams(one, LayoutParams.WRAP_CONTENT);
        l.topMargin = dp(wide ? 20 : 26);
        r.topMargin = dp(wide ? 16 : 22);
        r.leftMargin = wide ? dp(24) : 0;
        left.setLayoutParams(l);
        right.setLayoutParams(r);
    }

    private static LinearLayout column(Context c) {
        LinearLayout l = new LinearLayout(c);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    /** A line over each row but the first that shows; round ends for the focus edge. */
    private void lines(LinearLayout card) {
        int first = -1, last = -1;
        for (int i = 0; i < card.getChildCount(); i++) if (card.getChildAt(i).getVisibility() == VISIBLE) { if (first < 0) first = i; last = i; }
        for (int i = 0; i < card.getChildCount(); i++) card.getChildAt(i).setBackground(rowBack(i == first, i == last));
        card.setVisibility(first < 0 ? GONE : VISIBLE);
    }

    private Drawable rowBack(boolean first, boolean last) {
        float t = first ? dp(14) : 0, b = last ? dp(14) : 0;
        float[] corners = {t, t, t, t, b, b, b, b};
        StateListDrawable s = new StateListDrawable();
        GradientDrawable on = round(LINE, 0, 0), focus = round(LINE, 0, accent);
        on.setCornerRadii(corners);
        focus.setCornerRadii(corners);
        s.addState(new int[] {android.R.attr.state_pressed}, on);
        s.addState(new int[] {android.R.attr.state_focused}, focus);
        s.addState(new int[0], first ? new ColorDrawable(Color.TRANSPARENT) : new TopLine(dp(1)));
        return s;
    }

    private Drawable states(int color, int pressed, int radius, int edge) {
        StateListDrawable s = new StateListDrawable();
        s.addState(new int[] {android.R.attr.state_pressed}, round(pressed, radius, 0));
        s.addState(new int[] {android.R.attr.state_focused}, round(color, radius, edge));
        s.addState(new int[0], round(color, radius, 0));
        return s;
    }

    private GradientDrawable round(int color, int radius, int edge) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(color);
        g.setCornerRadius(dp(radius));
        if (edge != 0) g.setStroke(dp(2), edge);
        return g;
    }

    private static int lighter(int c) {
        return Color.rgb((Color.red(c) * 3 + 255) / 4, (Color.green(c) * 3 + 255) / 4, (Color.blue(c) * 3 + 255) / 4);
    }

    private static TextView text(Context c, String s, int size, int color) {
        TextView t = new TextView(c);
        t.setText(s);
        t.setTextSize(size);
        t.setTextColor(color);
        return t;
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    // ---- drawings ----

    private abstract static class Plain extends Drawable {
        final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        @Override public void setAlpha(int a) { paint.setAlpha(a); }
        @Override public void setColorFilter(ColorFilter f) { paint.setColorFilter(f); }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    private static final class TopLine extends Plain {
        private final int high;
        TopLine(int high) { this.high = high; paint.setColor(LINE); }
        @Override public void draw(Canvas c) { c.drawRect(getBounds().left, getBounds().top, getBounds().right, getBounds().top + high, paint); }
    }

    /** Line drawings on a 24 x 24 grid; no icon: the play arrow. */
    private static final class Drawing extends Plain {
        private final Path path = new Path();

        Drawing(Icon icon, int color) {
            paint.setColor(color);
            paint.setStrokeWidth(1.8f);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeJoin(Paint.Join.ROUND);
            paint.setStyle(icon == null ? Paint.Style.FILL_AND_STROKE : Paint.Style.STROKE);
            if (icon == null) { line(true, 7, 4, 20, 12, 7, 20); return; }
            switch (icon) {
                case LANGUAGE:
                    path.addCircle(12, 12, 9, Path.Direction.CW);
                    path.addOval(8, 3, 16, 21, Path.Direction.CW);
                    line(false, 3, 12, 21, 12);
                    break;
                case PATCH:   // a speech bubble with text
                    line(true, 4, 4, 20, 4, 20, 16, 12, 16, 7, 20.5f, 7, 16, 4, 16);
                    line(false, 8, 8.5f, 16, 8.5f);
                    line(false, 8, 12, 13, 12);
                    break;
                case MUSIC:
                    line(false, 9, 18, 9, 5, 20, 3, 20, 16);
                    path.addCircle(6.5f, 18, 2.5f, Path.Direction.CW);
                    path.addCircle(17.5f, 16, 2.5f, Path.Direction.CW);
                    break;
                case MAP:
                    line(true, 9, 4, 3, 6.5f, 3, 20.5f, 9, 18, 15, 20.5f, 21, 18, 21, 4, 15, 6.5f);
                    line(false, 9, 4, 9, 18);
                    line(false, 15, 6.5f, 15, 20.5f);
                    break;
                case PERSON:
                    path.addCircle(12, 8, 4, Path.Direction.CW);
                    path.moveTo(4, 21);
                    path.cubicTo(4, 16, 7.5f, 13, 12, 13);
                    path.cubicTo(16.5f, 13, 20, 16, 20, 21);
                    break;
                case PLACE:   // a house
                    line(false, 3, 11, 12, 4, 21, 11);
                    line(false, 5.5f, 9.5f, 5.5f, 20, 18.5f, 20, 18.5f, 9.5f);
                    line(false, 10, 20, 10, 14, 14, 14, 14, 20);
                    break;
                case SAVE:
                    line(true, 4, 4, 17, 4, 20, 7, 20, 20, 4, 20);
                    line(false, 8, 4, 8, 9, 15, 9, 15, 4);
                    line(false, 8, 20, 8, 14, 16, 14, 16, 20);
                    break;
                default:      // TOOLS: three sliders
                    for (int i = 0; i < 3; i++) {
                        float y = 6 + i * 6, x = i == 1 ? 15 : 9;
                        line(false, 3, y, x - 2, y);
                        line(false, x + 2, y, 21, y);
                        path.addCircle(x, y, 2, Path.Direction.CW);
                    }
            }
        }

        private void line(boolean closed, float... p) {
            path.moveTo(p[0], p[1]);
            for (int i = 2; i < p.length; i += 2) path.lineTo(p[i], p[i + 1]);
            if (closed) path.close();
        }

        @Override public void draw(Canvas c) {
            c.save();
            c.translate(getBounds().left, getBounds().top);
            c.scale(getBounds().width() / 24f, getBounds().height() / 24f);
            c.drawPath(path, paint);
            c.restore();
        }
    }
}
