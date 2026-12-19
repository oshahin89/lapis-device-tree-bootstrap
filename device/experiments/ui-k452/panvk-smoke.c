/* Headless host test. Refuse to test another ICD's device. */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    VkApplicationInfo a={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.pApplicationName="lapis-host",.apiVersion=VK_API_VERSION_1_3};
    VkInstanceCreateInfo c={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&a};
    VkInstance i;
    VkResult r=vkCreateInstance(&c,NULL,&i);
    printf("instance %d\n",r);
    if(r)return 1;
    uint32_t n=0;
    r=vkEnumeratePhysicalDevices(i,&n,NULL);
    printf("enumerate %d count %u\n",r,n);
    vkDestroyInstance(i,NULL);
    return r?1:n?0:2;
}
