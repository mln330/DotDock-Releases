/* Local synthetic fixture CLI, never invoke with real credentials or callbacks. */
#include "http_bounds.h"
#include <stdlib.h>
#include <stdio.h>
int main(int argc,char **argv){
 char b[2048];size_t n;
 if(argc!=6)return 2;
 if(!dd_make_signed_post(b,sizeof(b),&n,"callback.example.com","callback.example.com",
    "/opaque/challenge","/opaque/challenge",(size_t)strtoul(argv[1],NULL,10),
    argv[2],argv[3],argv[4],argv[5]))return 3;
 return fwrite(b,1,n,stdout)==n?0:4;
}
