#include "wkws.h"
#include <string.h>
int wk_keyword_known(uint32_t id){return id>=1&&id<=3;}
int wk_keyword_enabled(uint32_t id){return wk_keyword_known(id);}
int wk_keyword_slot(uint32_t id){return wk_keyword_known(id)?(int)id-1:-1;}
const char *wk_keyword(uint32_t id){return id==1?"STOP":id==2?"YES":id==3?"HELP":"UNKNOWN";}
const char *wk_source_name(wk_source source){(void)source;return "unknown";}
