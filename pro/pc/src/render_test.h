/* Part of PSP-Projector Pro. Copyright (C) 2026 Mahir Hassan. All rights reserved.
 * Not covered by the licence of the files outside this folder. */
/*
 * "PSP-Projector.exe --render-test FOLDER": the Direct3D picture tried
 * without a window or a PSP (render_test.cpp).
 */
#pragma once

namespace ppj {

/* Returns the process's exit code: 0 when everything could be drawn. */
int render_test_main(const wchar_t* command_line);

}  // namespace ppj
