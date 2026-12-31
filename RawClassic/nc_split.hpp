// Per-pixel hue separation in D50 Lab. No spatial or semantic input.
RGB ncSplit(RGB base, RGB styled, float amount) {
  auto f = [](float t) {
    return t > .00885645f ? cbrtf(t) : 7.787037f * t + 16.f / 116;
  };
  auto inv = [](float t) {
    return t > 6.f / 29 ? t * t * t : (t - 16.f / 116) / 7.787037f;
  };
  auto lab = [&](RGB x) {
    float y = f(luminance(x));
    float a =
        500 *
        (f((.797675f * x[0] + .135192f * x[1] + .031353f * x[2]) / .96422f) -
         y);
    return RGB{y, a, 200 * (y - f(x[2]))};
  };
  auto [y, a, b] = lab(base);
  float c = sqrtf(a * a + b * b);
  if (c <= 2)
    return styled;
  float gate = smooth((c - 2) / 9) * smooth((116 * y - 20) / 23) *
               smooth((113 - 116 * y) / 18);
  // Cosine affinities around orange-red and cyan. Soft knees at low chroma.
  float warm = smooth(((.788f * a + .616f * b) / c - .51f) / .43f);
  float cool = smooth(((-.848f * a - .53f * b) / c - .08f) / .74f);
  if (gate == 0 || warm + cool == 0)
    return styled;
  auto [fy, A, B] = lab(styled);
  float boost = c / (1 + c / 26);
  A += amount * gate *
       (warm * (.91f * (a - A) + .38f * boost) - cool * .32f * boost);
  B += amount * gate *
       (warm * (.91f * (b - B) + .18f * boost) - cool * .21f * boost);
  // Invert ProPhoto XYZ at fixed Y, limiting the entire vector at gamut edges.
  float X = .96422f * inv(fy + A / 500), Y = luminance(styled),
        blue = inv(fy - B / 200);
  float red =
      (X - .031353f * blue - .135192f * (Y - .00009f * blue) / .71187f) /
      (.797675f - .135192f * .28804f / .71187f);
  RGB target = {red, (Y - .28804f * red - .00009f * blue) / .71187f, blue};
  float k = 1;
  for (int j = 0; j < 3; j++) {
    float delta = target[j] - styled[j];
    if (target[j] > 1)
      k = min(k, (1 - styled[j]) / delta);
    if (target[j] < 0)
      k = min(k, -styled[j] / delta);
  }
  for (int j = 0; j < 3; j++)
    styled[j] += k * (target[j] - styled[j]);
  return styled;
}
