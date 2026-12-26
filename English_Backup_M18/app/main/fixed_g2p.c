/* Fixed model-bound command registration: no generic text conversion or model changes.
 * Link wrapper covers the binary loader's reference to the old add API.
 * Default English commands are copied exactly from the unchanged packed model;
 * runtime model initialization is refused if any unexpected text is requested. */
#include "fixed_g2p.h"
#include "esp_mn_speech_commands.h"
#include <ctype.h>
#include <stddef.h>
static unsigned faults;
static const struct {const char *word,*phonemes;} registry[]={
 {"TELL ME A JOKE","TfL Mm c qbK"},
 {"SING A SONG","Sgl c Sel"},
 {"PLAY NEWS CHANNEL","PLd NoZ paNcL"},
 {"TURN ON MY SOUNDBOX","TkN nN Mi StNDBnKS"},
 {"TURN OFF MY SOUNDBOX","TkN eF Mi StNDBnKS"},
 {"TURN OF MY SOUNDBOX","TkN cV Mi StNDBnKS"},
 {"HIGHEST VOLUME","hicST VnLYoM"},
 {"LOWEST VOLUME","LbcST VnLYoM"},
 {"INCREASE THE VOLUME","gNKRmS jc VnLYoM"},
 {"DECREASE THE VOLUME","DgKRmS jc VnLYoM"},
 {"TURN ON THE TV","TkN nN jc TmVm"},
 {"TURN OFF THE TV","TkN eF jc TmVm"},
 {"TURN OF THE TV","TkN cV jc TmVm"},
 {"MAKE ME A TEA","MdK Mm c Tm"},
 {"MAKE ME A COFFEE","MdK Mm c KnFm"},
 {"TURN ON THE LIGHT","TkN nN jc LiT"},
 {"TURN OFF THE LIGHT","TkN eF jc LiT"},
 {"TURN OF THE LIGHT","TkN cV jc LiT"},
 {"CHANGE THE COLOR TO RED","pdNq jc KcLk To RfD"},
 {"CHANGE THE COLOR TO GREEN","pdNq jc KcLk To GRmN"},
 {"TURN ON ALL THE LIGHTS","TkN nN eL jc LiTS"},
 {"TURN OFF ALL THE LIGHTS","TkN eF eL jc LiTS"},
 {"TURN OF ALL THE LIGHTS","TkN cV eL jc LiTS"},
 {"TURN ON THE AIR CONDITIONER","TkN nN jc fR KcNDgscNk"},
 {"TURN OFF THE AIR CONDITIONER","TkN eF jc fR KcNDgscNk"},
 {"TURN OF THE AIR CONDITIONER","TkN cV jc fR KcNDgscNk"},
 {"SET THE TEMPERATURE TO SIXTEEN DEGREES","SfT jc TfMPRcpk To SgKSTmN DgGRmZ"},
 {"SET THE TEMPERATURE TO SEVENTEEN DEGREES","SfT jc TfMPRcpk To SfVcNTmN DgGRmZ"},
 {"SET THE TEMPERATURE TO EIGHTEEN DEGREES","SfT jc TfMPRcpk To dTmN DgGRmZ"},
 {"SET THE TEMPERATURE TO NINETEEN DEGREES","SfT jc TfMPRcpk To NiNTmN DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY DEGREES","SfT jc TfMPRcpk To TWfNTm DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY ONE DEGREES","SfT jc TfMPRcpk To TWfNTm WcN DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY TWO DEGREES","SfT jc TfMPRcpk To TWfNTm To DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY THREE DEGREES","SfT jc TfMPRcpk To TWfNTm vRm DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY FOUR DEGREES","SfT jc TfMPRcpk To TWfNTm FeR DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY FIVE DEGREES","SfT jc TfMPRcpk To TWfNTm FiV DgGRmZ"},
 {"SET THE TEMPERATURE TO TWENTY SIX DEGREES","SfT jc TfMPRcpk To TWfNTm SgKS DgGRmZ"},
 {"LOWEST FAN SPEED","LbcST FaN SPmD"},
 {"MEDIUM FAN SPEED","MmDmcM FaN SPmD"},
 {"HIGHEST FAN SPEED","hicST FaN SPmD"},
 {"AUTO ADJUST THE FAN SPEED","eTb cqcST jc FaN SPmD"},
 {"DECREASE THE FAN SPEED","DgKRmS jc FaN SPmD"},
 {"INCREASE THE FAN SPEED","gNKRmS jc FaN SPmD"},
 {"INCREASE THE TEMPERATURE","gNKRmS jc TfMPRcpk"},
 {"DECREASE THE TEMPERATURE","DgKRmS jc TfMPRcpk"},
 {"COOLING MODE","KoLgl MbD"},
 {"HEATING MODE","hmTgl MbD"},
 {"VENTILATION MODE","VfNTcLdscN MbD"},
 {"DEHUMIDIFY MODE","DmhYoMgDcFi MbD"},
 {"stop","STnP"},
 {"yes","YfS"},
 {"help","hfLP"},
};
unsigned m16b_registration_faults(void){return faults;}
unsigned m16b_registry_entries(void){return sizeof(registry)/sizeof(registry[0]);}
static int equal(const char *a,const char *b){for(unsigned n=0;n<128;n++){unsigned char x=(unsigned char)a[n],y=(unsigned char)b[n];if(tolower(x)!=tolower(y))return 0;if(!x)return 1;}return 0;}
esp_err_t __wrap_esp_mn_commands_add(int id,const char *word){
 if(word)for(unsigned i=0;i<m16b_registry_entries();i++)if(equal(word,registry[i].word))return esp_mn_commands_phoneme_add(id,word,registry[i].phonemes);
 faults++;return ESP_ERR_INVALID_ARG;
}
