#pragma once
namespace ui {
void init();
void top(const char* url,const char* state,const char* file,unsigned received,unsigned total,bool verifying,bool portuguese);
void menu(const char* title,const char* const* lines,unsigned count,unsigned selected,const char* footer);
}
