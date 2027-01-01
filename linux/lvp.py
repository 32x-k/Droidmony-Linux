# SPDX-License-Identifier: AGPL-3.0-only OR MIT
# Original Linux rendering adapter code. See licenses/Renderer-MIT.txt.
"""Generate both halves of the fixed LP64 Vulkan adapter ABI from Khronos XML."""
import hashlib
import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET

raw=Path(sys.argv[1]).read_bytes()
if hashlib.sha256(raw).hexdigest()!='006807a47518e9ab23ecf7f4c95d936aab477a20d27a9a7ac23cedefb7210178':
    sys.exit('Unexpected Khronos registry. Recheck XML license and ABI.')
registry=ET.fromstring(raw)
licenses=Path(__file__).resolve().parent.parent/'licenses'
notice=('/* Original adapter templates under MIT. Registry declarations from vk.xml under MIT.\n'
        +(licenses/'Renderer-MIT.txt').read_text()+'\n'
        +(licenses/'Khronos-MIT.txt').read_text()+'*/\n')
out=Path(sys.argv[2])

def vulkan(node):
    return 'vulkan' in node.get('api','vulkan').split(',')

def declaration(node):
    data=''.join(node.itertext())
    name=node.findtext('name')
    # Arrays in function parameters decay to pointers, including blendConstants.
    return re.sub(r'\b'+name+r'\[[^\]]*\]$', '*'+name, data)

core=set()
for group in registry.findall('./feature')+registry.findall('./extensions/extension'):
    if not vulkan(group):
        continue
    if group.tag=='extension' and group.get('name') not in {
        'VK_EXT_external_memory_host', 'VK_KHR_push_descriptor',
        'VK_EXT_extended_dynamic_state', 'VK_EXT_extended_dynamic_state2',
        'VK_EXT_extended_dynamic_state3', 'VK_EXT_vertex_input_dynamic_state',
        'VK_EXT_color_write_enable', 'VK_KHR_pipeline_executable_properties'}:
        continue
    for item in group.findall('require'):
        if vulkan(item):
            core.update(n.get('name') for n in item.findall('command') if vulkan(n))
core.difference_update(['vkGetInstanceProcAddr','vkGetDeviceProcAddr'])
if sys.argv[3:] not in ([],['--batch'],['--igpu']):
    sys.exit('Expected only an optional --batch or --igpu')
# The RADV adapter imports a duplicate DMA-BUF file descriptor. Do not
# expose any export command (or the unused host-pointer import extension).
radv=sys.argv[3:]==['--igpu']
if radv:
    core.discard('vkGetMemoryHostPointerPropertiesEXT')
    core.add('vkGetMemoryFdPropertiesKHR')
batch=sys.argv[3:]==['--batch']
scalars=['vkCmdBindPipeline','vkCmdBindIndexBuffer','vkCmdDraw','vkCmdDrawIndexed',
         'vkCmdSetStencilReference','vkCmdSetStencilWriteMask','vkCmdSetStencilCompareMask',
         'vkCmdEndRenderPass','vkCmdDispatch','vkCmdFillBuffer','vkCmdSetLineWidth']
commands={}
for item in registry.findall('./commands/command'):
    if not vulkan(item):
        continue
    if item.get('alias') in core:
        commands[item.get('name')]=commands[item.get('alias')]
    elif item.findtext('proto/name') in core:
        commands[item.findtext('proto/name')]=item

records,stubs,entries,cases=[],[],[],[]
for index,(name,item) in enumerate(sorted(commands.items()),1):
    result=item.findtext('proto/type')
    params=[p for p in item.findall('param') if vulkan(p)]
    names=[p.findtext('name') for p in params]
    decl=[declaration(p) for p in params]
    spec='Args_'+name
    records.append('typedef struct { '+'; '.join(decl)+'; } '+spec+';')
    records.append(f'_Static_assert(sizeof({spec}) <= 256, "{name}");')
    send=f'call_cpu({index}, &packet, sizeof packet)'
    body=send if result=='void' else f'return ({result}){send}'
    if batch:
        records.append(f'enum {{ OP_{name}={index} }};')
        if name in scalars and any('*' in d for d in decl):
            raise ValueError('pointer in scalar command '+name)
        if name.startswith('vkCmd'):
            if result!='void' or names[0]!='commandBuffer':
                raise ValueError('unhandled recording command '+name)
            body=f'if (!record_command(commandBuffer,{index},&packet)) {body}'
        elif name in ('vkBeginCommandBuffer','vkResetCommandBuffer','vkEndCommandBuffer'):
            body=f'release_commands(commandBuffer,{int(name!="vkEndCommandBuffer")}); {body}'
        elif name=='vkFreeCommandBuffers':
            body='for (uint32_t i=0;i<commandBufferCount;++i) release_commands(pCommandBuffers[i],1); '+body
    stubs.append(f'static {result} dm_{name}({", ".join(decl)}) {{'
                 f' {spec} packet={{ {", ".join(names)} }}; {body}; }}')
    entries.append(f'ITEM({name})')
    # Allocators belong to the address space that implements Vulkan. Never
    # pass AArch64 callback addresses to a native x86_64 driver.
    args=['NULL' if p.findtext('type')=='VkAllocationCallbacks' else 'a->'+n
          for p,n in zip(params,names)]
    before,after='',''
    if name=='vkCreateInstance':
        before='VkInstanceCreateInfo ci=*a->pCreateInfo; ci.pNext=NULL;'
        args[0]='&ci'
        after='if (!res) remember_device_resolver(*a->pInstance);'
    if name=='vkCreateDevice':
        before='if (!safe_features(a->pCreateInfo)) return VK_ERROR_FEATURE_NOT_PRESENT;'
    call=f'((PFN_{name})fn)({", ".join(args)})'
    if radv:
        # Preserve the numeric indices of the base memory types on every
        # query path, including Vulkan 1.0, 1.1, KHR aliases and DMA-BUFs.
        if name=='vkEnumerateDeviceExtensionProperties':
            call=f'dm_extensions((PFN_{name})fn,{", ".join(args)})'
        if name=='vkGetPhysicalDeviceMemoryProperties':
            after='dm_properties(a->pMemoryProperties);'
        if name in ('vkGetPhysicalDeviceMemoryProperties2','vkGetPhysicalDeviceMemoryProperties2KHR'):
            after='dm_properties(&a->pMemoryProperties->memoryProperties);'
        if name in ('vkGetPhysicalDeviceFeatures2','vkGetPhysicalDeviceFeatures2KHR'):
            after='dm_features(a->pFeatures);'
        if name=='vkCreateDevice':
            before+=' if (!dm_device_allowed(a->pCreateInfo)) return VK_ERROR_FEATURE_NOT_PRESENT;'
        if name=='vkAllocateMemory':
            before='if (!dm_memory_index(a->pAllocateInfo->memoryTypeIndex)) return VK_ERROR_FEATURE_NOT_PRESENT;'
        if name=='vkGetMemoryFdPropertiesKHR':
            after='if (!res) a->pMemoryFdProperties->memoryTypeBits &= atomic_load(&dm_memory_bits);'
        if 'pMemoryRequirements' in names:
            member='memoryRequirements.' if 'VkMemoryRequirements2' in decl[-1] else ''
            after=f'a->pMemoryRequirements->{member}memoryTypeBits &= atomic_load(&dm_memory_bits);'
    action=f'{call}; {after} return 0;' if result=='void' else f'{result} res={call}; {after} return (uint64_t)res;'
    cases.append(f'case {index}: {{ if (size!=sizeof({spec})) return VK_ERROR_UNKNOWN;'
                 f' const {spec} *a=packet; {before} {action} }}')
# A stale guest layer must not be allowed to resolve an index into a
# different function in the native layer. Both halves use this same header.
if batch:
    records.append('#define DM_SCALARS(X) '+' '.join(f'X({n},Args_{n})' for n in scalars))
    records.append('#define DM_BATCH_VERSION 1')
abi=hashlib.sha256('\n'.join(records+entries+stubs+cases).encode()).hexdigest()[:16]
records.append(f'#define DM_LVP_ABI UINT64_C(0x{abi})')
for name,lines in [('packets.h',records),('stubs.h',stubs),('commands.inc',entries),('calls.inc',cases)]:
    (out/name).write_text(notice+'\n'.join(lines)+'\n')
print('Generated',len(entries),'typed Mesa driver calls')

# The two sides use the same LP64 ABI. Only objects read by value need
# definitions. Keep unrelated extension types opaque. No vendor headers.
types={n.get('name',n.findtext('name')):n for n in registry.findall('./types/type') if vulkan(n)}
# Keep both notices in the generated libraries as well as the source outputs.
api=['#pragma once',
     'static const char dm_vk_licenses[] __attribute__((used)) = '+json.dumps(notice)+';','#include <stdint.h>','#include <stddef.h>',
     '_Static_assert(sizeof(void*)==8 && sizeof(long)==8, "LP64 only");',
     'typedef void (*PFN_vkVoidFunction)(void);']
defined=set()
layout=[]
def emit(name,complete=False):
    if not name.startswith('Vk'):
        return
    t=types[name]
    if 'alias' in t.attrib:
        emit(t.get('alias'),complete)
    if name not in defined:
        defined.add(name)
        kind=t.get('category')
        if 'alias' in t.attrib:
            api.append(f'typedef {t.get("alias")} {name};')
        elif kind=='handle':
            api.append(f'typedef struct {name}_T *{name};')
        elif kind in ('struct','union'):
            api.append(f'typedef {kind} {name} {name};')
        elif kind=='enum':
            api.append(f'typedef {"int32_t" if name=="VkResult" else "uint32_t"} {name};')
        elif kind in ('basetype','bitmask'):
            base=t.findtext('type')
            emit(base)
            api.append(f'typedef {base} {name};')
        else:
            raise ValueError(name)
    if not complete or name in layout or 'alias' in t.attrib:
        return
    if t.get('category') not in ('struct','union'):
        return
    members=[]
    for m in t.findall('member'):
        if not vulkan(m):
            continue
        decl=''.join([m.text or '']+[(e.text or '')+(e.tail or '') for e in m if e.tag!='comment']).strip()
        emit(m.findtext('type'),'*' not in decl)
        members.append(decl+';')
    api.append(t.get('category')+' '+name+' { '+' '.join(members)+' };')
    layout.append(name)

if radv:
    for key in ('VK_MAX_MEMORY_TYPES','VK_MAX_MEMORY_HEAPS','VK_MAX_EXTENSION_NAME_SIZE','VK_FALSE',
                'VK_INCOMPLETE','VK_ERROR_INITIALIZATION_FAILED','VK_ERROR_OUT_OF_HOST_MEMORY'):
        value=registry.find(f"./enums/enum[@name='{key}']").attrib['value']
        api.append(f'#define {key} ({value})')
    amd=registry.find("./extensions/extension[@name='VK_AMD_device_coherent_memory']")
    for entry in amd.findall('./require/enum'):
        key=entry.get('name')
        if 'bitpos' in entry.attrib:
            value=1<<int(entry.get('bitpos'))
        elif 'offset' in entry.attrib:
            value=1000000000+1000*(int(amd.get('number'))-1)+int(entry.get('offset'))
        else:
            value=entry.attrib['value']
        api.append(f'#define {key} {value}')
    for typ in ('VkPhysicalDeviceMemoryProperties2','VkPhysicalDeviceFeatures2','VkBaseOutStructure',
                'VkPhysicalDeviceCoherentMemoryFeaturesAMD','VkExtensionProperties','VkMemoryAllocateInfo',
                'VkMemoryFdPropertiesKHR','VkMemoryRequirements2'):
        emit(typ,True)
for typ in ('VkInstanceCreateInfo','VkDeviceCreateInfo','VkBaseInStructure','VkViewport',
            'VkRect2D','VkClearColorValue','VkImageMemoryBarrier','VkImageSubresourceRange'):
    emit(typ,True)
for name in sorted(commands)+['vkGetDeviceProcAddr']:
    item=commands.get(name)
    if item is None:
        item=registry.find("./commands/command/proto/[name='vkGetDeviceProcAddr']/..")
    result=item.findtext('proto/type')
    emit(result)
    params=[]
    for param in item.findall('param'):
        if vulkan(param):
            emit(param.findtext('type'))
            params.append(declaration(param))
    api.append(f'typedef {result} (*PFN_{name})({", ".join(params)});')
for name in ('VK_SUCCESS','VK_ERROR_UNKNOWN','VK_ERROR_FEATURE_NOT_PRESENT','VK_ERROR_EXTENSION_NOT_PRESENT'):
    value=registry.find(f"./enums[@name='VkResult']/enum[@name='{name}']").attrib['value']
    api.append(f'#define {name} ({value})')
ext=registry.find("./extensions/extension[@name='VK_EXT_device_memory_report']")
key='VK_STRUCTURE_TYPE_DEVICE_DEVICE_MEMORY_REPORT_CREATE_INFO_EXT'
offset=ext.find(f"./require/enum[@name='{key}']").attrib['offset']
api.append(f'#define {key} {1000000000+1000*(int(ext.get("number"))-1)+int(offset)}')
(out/'dm_vk.h').write_text(notice+'\n'.join(api)+'\n')
