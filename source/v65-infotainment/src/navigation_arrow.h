#ifndef VISTEON_NAVIGATION_ARROW_H
#define VISTEON_NAVIGATION_ARROW_H
/* Shared drawing using each renderer's existing line() primitive. */
static void vn_arrow(float x,float y,float s,unsigned m,uint32_t c){
#define VL(a,b,d,e) line(x+(a)*s,y+(b)*s,x+(d)*s,y+(e)*s,2.4f*s,c)
    switch(m){
    case 1: case 2:{int k=m==1?-1:1;VL(0,9,0,-3);VL(0,-3,k*10,-3);VL(k*10,-3,k*5,-8);VL(k*10,-3,k*5,2);break;}
    case 3:VL(0,9,0,-9);VL(0,-9,-5,-4);VL(0,-9,5,-4);break;
    case 4:VL(5,9,5,-5);VL(5,-5,2,-9);VL(2,-9,-5,-9);VL(-5,-9,-8,-5);VL(-8,-5,-8,6);VL(-8,6,-13,1);VL(-8,6,-3,1);break;
    case 5: case 6:{int k=m==5?-1:1;VL(0,9,0,2);VL(0,2,k*9,-8);VL(k*9,-8,k*2,-8);VL(k*9,-8,k*9,-1);break;}
    case 7:/* Generic roundabout, no exit number in V48. */
        VL(0,10,0,6);VL(0,6,-6,3);VL(-6,3,-8,-3);VL(-8,-3,-4,-8);VL(-4,-8,3,-8);VL(3,-8,7,-4);VL(7,-4,7,0);VL(7,0,12,-4);VL(7,0,2,-4);break;
    case 8:VL(-6,10,-6,-10);VL(-6,-10,8,-10);VL(8,-10,4,-5);VL(4,-5,8,0);VL(8,0,-6,0);break;
    default:VL(-6,0,6,0);break;
    }
#undef VL
}
#endif
