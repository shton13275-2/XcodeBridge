#include "objc_class_graph.h"
#include <stdio.h>
#include <string.h>
static void copy_test_string(char *destination, size_t capacity,
                              const char *source) {
    size_t length = strlen(source);
    if (length >= capacity) length = capacity - 1u;
    memcpy(destination, source, length);
    destination[length] = '\0';
}
static void set_class(xb9_objc_metadata_class *r,const char *name,
                      uint64_t address,uint64_t super_address) {
    memset(r,0,sizeof(*r)); r->class_vm_address=address;
    r->superclass_vm_address=super_address; copy_test_string(r->name,sizeof(r->name),name);
}
static void set_bound(xb9_objc_metadata_class *r,int32_t ordinal,
                      const char *symbol) {
    r->superclass_vm_address=0u; r->superclass_is_bound=1u;
    r->superclass_library_ordinal=ordinal;
    copy_test_string(r->superclass_import_symbol,
                     sizeof(r->superclass_import_symbol),symbol);
}
static int test_ordinal_and_local_resolution(void) {
    xb9_objc_metadata_class app[2],base[2];
    const char *deps[]={"@rpath/libBase.dylib"};
    xb9_objc_metadata_image_view images[2];
    xb9_objc_class_graph_node nodes[4]; size_t count=0u;
    set_class(&app[0],"Child",0x1000u,0u);
    set_bound(&app[0],1,"_OBJC_CLASS_$_Parent");
    set_class(&app[1],"Orphan",0x1100u,0u);
    set_bound(&app[1],1,"_OBJC_CLASS_$_Missing");
    set_class(&base[0],"Parent",0x2000u,0u);
    set_class(&base[1],"LocalChild",0x2040u,0x2000u);
    memset(images,0,sizeof(images));
    puts("XB9_120_TEST1_INPUTS_READY"); fflush(stdout);
    images[0].dependency_install_names=deps; images[0].dependency_count=1u;
    images[0].classes=app; images[0].class_count=2u;
    images[1].install_name="@rpath/libBase.dylib";
    images[1].classes=base; images[1].class_count=2u;
    puts("XB9_120_TEST1_BEFORE_LINK"); fflush(stdout);
    {
        xb9_objc_class_graph_status status =
            xb9_objc_class_graph_link(images,2u,nodes,4u,&count);
        printf("XB9_120_TEST1_STATUS=%u COUNT=%zu\\n",
               (unsigned)status, count);
        fflush(stdout);
        if(status!=XB9_OBJC_CLASS_GRAPH_OK||count!=4u)return 1;
    }
    puts("XB9_120_TEST1_AFTER_LINK"); fflush(stdout);
    if(nodes[0].superclass_resolution!=XB9_OBJC_SUPERCLASS_RESOLVED_IMPORTED||
       nodes[0].superclass_image_index!=1u||
       nodes[0].superclass_class_index!=0u)return 2;
    if(nodes[1].superclass_resolution!=XB9_OBJC_SUPERCLASS_UNRESOLVED||
       nodes[2].superclass_resolution!=XB9_OBJC_SUPERCLASS_ROOT)return 3;
    if(nodes[3].superclass_resolution!=XB9_OBJC_SUPERCLASS_RESOLVED_LOCAL||
       nodes[3].superclass_image_index!=1u||
       nodes[3].superclass_class_index!=0u)return 4;
    return 0;
}
static int test_ambiguous_and_capacity(void) {
    xb9_objc_metadata_class app[1],base_a[1],base_b[1];
    const char *deps[]={"@rpath/libBase.dylib"};
    xb9_objc_metadata_image_view images[3];
    xb9_objc_class_graph_node nodes[3]; size_t count=77u;
    set_class(&app[0],"Child",0x1000u,0u);
    set_bound(&app[0],1,"_OBJC_CLASS_$_Parent");
    set_class(&base_a[0],"Parent",0x2000u,0u);
    set_class(&base_b[0],"Parent",0x3000u,0u);
    memset(images,0,sizeof(images));
    images[0].dependency_install_names=deps; images[0].dependency_count=1u;
    images[0].classes=app; images[0].class_count=1u;
    images[1].install_name="@rpath/libBase.dylib";
    images[1].classes=base_a; images[1].class_count=1u;
    images[2].install_name="@rpath/libBase.dylib";
    images[2].classes=base_b; images[2].class_count=1u;
    nodes[0].image_index=77u;
    if(xb9_objc_class_graph_link(images,3u,nodes,2u,&count)!=
       XB9_OBJC_CLASS_GRAPH_CAPACITY_EXCEEDED||
       count!=0u||nodes[0].image_index!=77u)return 1;
    if(xb9_objc_class_graph_link(images,3u,nodes,3u,&count)!=
       XB9_OBJC_CLASS_GRAPH_OK||count!=3u||
       nodes[0].superclass_resolution!=XB9_OBJC_SUPERCLASS_AMBIGUOUS)return 2;
    return 0;
}
static int test_cycle_is_atomic(void) {
    xb9_objc_metadata_class classes[2]; xb9_objc_metadata_image_view image;
    xb9_objc_class_graph_node nodes[2]; size_t count=55u;
    set_class(&classes[0],"A",0x4000u,0x4040u);
    set_class(&classes[1],"B",0x4040u,0x4000u);
    memset(&image,0,sizeof(image)); image.classes=classes; image.class_count=2u;
    nodes[0].image_index=99u;
    if(xb9_objc_class_graph_link(&image,1u,nodes,2u,&count)!=
       XB9_OBJC_CLASS_GRAPH_CYCLE_DETECTED||
       count!=0u||nodes[0].image_index!=99u)return 1;
    return 0;
}
int main(void) {
    int result;
    puts("XB9_120_BEGIN_DEPENDENCY_ORDINAL_TEST");
    fflush(stdout);
    result=test_ordinal_and_local_resolution(); if(result!=0)return 10+result;
    puts("XB9_120_BEGIN_AMBIGUITY_TEST");
    fflush(stdout);
    result=test_ambiguous_and_capacity(); if(result!=0)return 20+result;
    puts("XB9_120_BEGIN_CYCLE_TEST");
    fflush(stdout);
    result=test_cycle_is_atomic(); if(result!=0)return 30+result;
    puts("XB9_120_DEPENDENCY_ORDINAL_AND_INSTALL_NAME_LINKING_OK");
    puts("XB9_120_LOCAL_IMPORTED_UNRESOLVED_AND_AMBIGUOUS_PARENTS_OK");
    puts("XB9_120_CLASS_GRAPH_CYCLE_AND_ATOMIC_FAILURE_OK");
    return 0;
}
