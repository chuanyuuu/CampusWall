import { ref } from 'vue';

/** 全局 UI 状态：移动端抽屉 */
export const drawerOpen = ref(false);
export function openDrawer() { drawerOpen.value = true; }
export function closeDrawer() { drawerOpen.value = false; }
export function toggleDrawer() { drawerOpen.value = !drawerOpen.value; }
