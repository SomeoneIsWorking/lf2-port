#include "guest_cursor.h"
#include "lf2_symbols.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    const unsigned sheet = 0x200940f0u;
    assert(guest_cursor_draw(LF2_Loading_Draw_AfterCursor, sheet, sheet));
    assert(guest_cursor_draw(LF2_FrontEnd_Menu_AfterCursor, sheet, sheet));
    assert(guest_cursor_draw(LF2_ModeMenu_Update_AfterCursor, sheet, sheet));
    assert(!guest_cursor_draw(LF2_FrontEnd_Menu_AfterCursor, sheet + 4, sheet));
    assert(!guest_cursor_draw(0x00428779u, sheet, sheet));
    assert(!guest_cursor_draw(LF2_FrontEnd_Menu_AfterCursor, 0, 0));
    puts("guest cursor: only the three cursor producers are declined");
    return 0;
}
