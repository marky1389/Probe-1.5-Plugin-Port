// PROBE 1.5 engine port - "FFT IN" harmonic analysis (see fftin.h)
//
// The original runs the x87 with 53-bit precision, so plain double arithmetic reproduces it.
#include "fftin.h"
#include "dsp.h"
#include <cmath>
#include <vector>

namespace probe {

void fftInPlace(double* a, int m)
{
    if (m == 0) return;
    const int n = 1 << m;
    const int nh = n / 2;
    // twiddle factors w[k-1] = (cos k*t, -sin k*t), k = 1 .. n/2-1, by complex rotation
    std::vector<double> w((size_t)(nh > 1 ? nh - 1 : 1) * 2);
    const double t = (std::atan(1.0) * 4.0) / (double)nh;
    const double c = std::cos(t), s = -std::sin(t);
    double wr = c, wi = s;
    for (int k = 0; k < nh - 1; k++) {
        w[2 * k] = wr;
        w[2 * k + 1] = wi;
        const double r = wr;
        wr = c * r - s * wi;
        wi = s * r + wi * c;
    }
    // decimation in frequency
    int stride = 1;
    int span = n;
    for (int stage = 0; stage < m; stage++) {
        span /= 2;
        for (int i = 0; i < n; i += 2 * span) {
            double* x = a + 2 * i;
            double* y = a + 2 * (i + span);
            const double xr = x[0], xi = x[1], yr = y[0], yi = y[1];
            y[0] = xr - yr;
            y[1] = xi - yi;
            x[0] = xr + yr;
            x[1] = xi + yi;
        }
        for (int k = 1; k < span; k++) {
            const double tr = w[2 * (k * stride - 1)], ti = w[2 * (k * stride - 1) + 1];
            for (int i = k; i < n; i += 2 * span) {
                double* x = a + 2 * i;
                double* y = a + 2 * (i + span);
                const double xr = x[0], xi = x[1], yr = y[0], yi = y[1];
                const double dr = xr - yr, di = xi - yi;
                y[0] = tr * dr - ti * di;
                y[1] = ti * dr + tr * di;
                x[0] = xr + yr;
                x[1] = xi + yi;
            }
        }
        stride *= 2;
    }
    // bit reversal
    int j = 0;
    for (int i = 1; i < n - 1; i++) {
        int k = nh;
        while (k <= j) { j -= k; k /= 2; }
        j += k;
        if (i < j) {
            std::swap(a[2 * i], a[2 * j]);
            std::swap(a[2 * i + 1], a[2 * j + 1]);
        }
    }
}

void hammingWindow(double* a, int n)
{
    const double step = (std::atan(1.0) * 8.0) / (double)(n - 1);
    for (int i = 0; i < n; i++) {
        const double w = 0.54 - std::cos((double)i * step) * 0.46;
        a[2 * i] = w * a[2 * i];
        a[2 * i + 1] = w * a[2 * i + 1];
    }
}

double harmonicAnalysis(int n, int width, double* a, double* dbOut, double* harm, double fs)
{
    const int half = n / 2;
    const double scale = 4.0 / ((double)n * (double)n);
    // remove everything below 20 Hz
    const int cut = ftol((double)n * 20.0 / fs);
    for (int k = cut; k >= 0; k--) { a[2 * k] = 0.0; a[2 * k + 1] = 0.0; }
    // power spectrum (and its level in dB for the display of the original)
    for (int k = 0; k < half; k++) {
        const double re = a[2 * k], im = a[2 * k + 1];
        const double p = (re * re + im * im) * scale;
        a[2 * k] = p;
        if (dbOut) dbOut[k] = std::log10(p <= 1e-14 ? 1e-14 : p) * 10.0;
    }
    // strongest band of width+1 bins and its centroid
    double best = -1.0, centroid = -1.0;
    for (int k = width; k < half; k++) {
        double sum = 0.0, wsum = 0.0;
        for (int j = k - width; j <= k; j++) {
            sum = sum + a[2 * j];
            wsum = (double)j * a[2 * j] + wsum;
        }
        if (sum > best) { best = sum; centroid = wsum / sum; }
    }
    const double f0 = centroid * fs / (double)n;
    harm[0] = 1.0;
    for (int h = 2; h <= 20; h++) {
        const double pos = (double)h * (double)n * f0 / fs;
        // (a silent sample gives no peak: the original then indexed outside its buffer)
        if (!(pos >= 0.0) || pos >= (double)half || !(best > 0.0)) { harm[h - 1] = 0.0; continue; }
        const int bin = ftol(pos) + width / 2;
        if (bin < half && bin - width >= 0) {
            double sum = 0.0;
            for (int j = bin - width; j <= bin; j++) sum = sum + a[2 * j];
            harm[h - 1] = std::sqrt(sum) / std::sqrt(best);
        } else {
            harm[h - 1] = 0.0;
        }
    }
    return f0;
}

namespace {
double clamp01(double h)
{
    // the original's comparisons send NaN to 0
    if (!(h <= 1.0)) return (h > 1.0) ? 1.0 : 0.0;
    if (h < 0.0 || h != h) return 0.0;
    return h;
}

void analyseBlock(const int16_t* s, int size, int m, double fs, double* out)
{
    std::vector<double> buf((size_t)size * 2), db((size_t)size);
    for (int i = 0; i < size; i++) { buf[2 * i] = (double)s[i] * 3.0517578125e-05; buf[2 * i + 1] = 0.0; }
    hammingWindow(buf.data(), size);
    fftInPlace(buf.data(), m);
    double harm[20];
    harmonicAnalysis(size, 4, buf.data(), db.data(), harm, fs);
    for (int k = 0; k < 20; k++) out[k] = clamp01(harm[k]);
}
} // namespace

int fftInAnalyse(const int16_t* s, size_t frames, int fs, FftInResult& r)
{
    if (frames * 2 < 0x400) return kFftInTooSmall;
    const int n = frames > 0x7fffffff ? 0x7fffffff : (int)frames;
    int m = 1;
    if (n > 2) {
        do { m++; } while ((1 << m) < n && m < 30);
    }
    m--;
    int size;
    size_t endStart = 0;
    if (m < 14) {
        size = 1 << m;
        r.twoSlots = false;
    } else {
        size = 0x2000;
        size_t i = (size_t)n - 1;
        while (i > 0x2000) {
            if (std::fabs((double)s[i] * 3.0517578125e-05) > 0.15) break;
            i--;
        }
        endStart = i - 0x2000;
        r.twoSlots = true;
        m = 13;
    }
    if (!r.twoSlots) {
        analyseBlock(s, size, m, (double)fs, r.single);
    } else {
        analyseBlock(s, size, m, (double)fs, r.start);
        analyseBlock(s + endStart, size, m, (double)fs, r.end);
    }
    return kFftInOk;
}

} // namespace probe
