package com.inesselene.arenavector;

import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.webkit.WebView;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
import com.getcapacitor.BridgeActivity;

/**
 * Pantalla completa inmersiva: oculta barra de estado y de navegación, dibuja también en la zona del
 * notch/cámara (cutout) y pasa a la página el tamaño de esa zona como variables CSS --cut-l/r/t/b (en px CSS),
 * para que el HUD y los menús la eviten sin dejar franjas negras.
 * Lo copia el workflow apk.yml sobre el MainActivity que genera `npx cap add android`.
 */
public class MainActivity extends BridgeActivity {
    private int cl, cr, ct, cb;

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Window w = getWindow();
        WindowCompat.setDecorFitsSystemWindows(w, false);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        View root = w.getDecorView();
        ViewCompat.setOnApplyWindowInsetsListener(root, (v, insets) -> {
            Insets c = insets.getInsetsIgnoringVisibility(WindowInsetsCompat.Type.displayCutout());
            cl = c.left; cr = c.right; ct = c.top; cb = c.bottom;
            v.setPadding(0, 0, 0, 0); // sin franjas negras: la página se encarga de esquivar el notch
            pushInsets();
            return ViewCompat.onApplyWindowInsets(v, insets);
        });
        hideBars();
        // la página puede no estar lista al primer aviso: se repite unas veces
        for (int ms : new int[] { 800, 2000, 5000 }) root.postDelayed(this::pushInsets, ms);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) { hideBars(); pushInsets(); }
    }

    @Override
    public void onResume() { super.onResume(); hideBars(); }

    private void hideBars() {
        Window w = getWindow();
        WindowInsetsControllerCompat c = WindowCompat.getInsetsController(w, w.getDecorView());
        c.hide(WindowInsetsCompat.Type.systemBars());
        c.setSystemBarsBehavior(WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
    }

    private void pushInsets() {
        if (getBridge() == null) return;
        WebView wv = getBridge().getWebView();
        if (wv == null) return;
        // también se quitan los márgenes que Capacitor pueda poner a la WebView para las barras del sistema
        wv.setPadding(0, 0, 0, 0);
        float d = getResources().getDisplayMetrics().density;
        String js = String.format(java.util.Locale.ROOT,
            "(function(){var s=document.documentElement.style;s.setProperty('--cut-l','%dpx');s.setProperty('--cut-r','%dpx');s.setProperty('--cut-t','%dpx');s.setProperty('--cut-b','%dpx');window.__avCut=[%d,%d,%d,%d];})()",
            Math.round(cl / d), Math.round(cr / d), Math.round(ct / d), Math.round(cb / d),
            Math.round(cl / d), Math.round(cr / d), Math.round(ct / d), Math.round(cb / d));
        wv.post(() -> wv.evaluateJavascript(js, null));
    }
}
