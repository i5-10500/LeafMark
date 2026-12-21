// Included inside Scintilla's EditView::LayoutLine, after glyph measurement.
if (vstyle.wrapState == WrapMode::whitespace) {
    ll->lines = 1;
    LeafMark::wrap(ll->chars.get(), ll->styles.get(), ll->positions.get(), ll->numCharsBeforeEOL, width,
                   [&](int cut) { ll->SetLineStart(ll->lines++, cut); });
    ll->validity = LineLayout::ValidLevel::lines;
    return;
}
