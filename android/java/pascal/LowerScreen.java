package pascal;

import android.app.Presentation;
import android.content.Context;
import android.graphics.PixelFormat;
import android.os.Bundle;
import android.view.Display;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowManager;

/** The second screen of a handheld that has two. The game draws on it, and hears where it is tapped. */
final class LowerScreen extends Presentation implements SurfaceHolder.Callback {
    LowerScreen(Context context, Display display) {
        super(context, display);
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        // Controllers belong to the screen touched last, and this one must not take them from the game.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        SurfaceView view = new SurfaceView(getContext());
        view.getHolder().setFormat(PixelFormat.RGBX_8888);
        view.getHolder().addCallback(this);
        view.setOnTouchListener((v, event) -> {
            if (event.getActionMasked() == MotionEvent.ACTION_DOWN && v.getWidth() > 0 && v.getHeight() > 0)
                GameActivity.lowerTap(event.getX() / v.getWidth(), event.getY() / v.getHeight());
            return true;
        });
        setContentView(view);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        GameActivity.lowerSurface(holder.getSurface());
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        GameActivity.lowerSurface(null);
    }
}
