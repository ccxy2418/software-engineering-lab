<script setup>
import {computed} from 'vue'
import {useRoute, useRouter} from 'vue-router'
import {
  Bowl,
  Box,
  ShoppingCart,
  Tickets,
  Bicycle,
  Shop,
  Setting,
  User,
  ArrowRight
} from '@element-plus/icons-vue'
import {user, role, roles, roleNames, setRole, clearSession, homeFor} from './session'
import {api} from './api'
const route = useRoute(), router = useRouter()
const links = computed(() => role.value === 'customer' ? [{ to:'/', label:'校内点餐', icon:Bowl },{ to:'/errands/new',label:'柜代送',icon:Box },{ to:'/orders',label:'我的订单',icon:Tickets },{ to:'/cart',label:'购物车',icon:ShoppingCart },{ to:'/account',label:'个人中心',icon:User }] : [{ to:homeFor(role.value),label:{ merchant:'商家工作台',courier:'配送工作台',admin:'平台管理' }[role.value],icon:{ merchant:Shop,courier:Bicycle,admin:Setting }[role.value] }])
function switchRole(value) {
  setRole(value);
  router.push(homeFor(value))
}
async function logout() {
  try {
    await api.post('/auth/logout')
  } catch { /* Local sign-out still removes the token if the server is unreachable. */
  } finally {
    clearSession();
    router.replace('/login')
  }
}
</script>
<template>
<router-view v-if="route.path === '/login'" />
<div v-else class="app-shell">
  <aside class="sidebar">
    <router-link to="/" class="brand">
      <span class="brand-mark">
        <el-icon>
          <Bowl />
        </el-icon>
      </span>
      <span>青禾校园<small>CAMPUS DELIVERY</small>
    </span>
  </router-link>
  <div class="sidebar-label">{{ roleNames[role] }}服务</div>
  <nav>
    <router-link v-for="link in links" :key="link.to" :to="link.to">
      <el-icon>
        <component :is="link.icon" />
      </el-icon>{{ link.label }}<el-icon class="nav-arrow">
      <ArrowRight />
    </el-icon>
  </router-link>
</nav>
<div class="sidebar-note">
  <span class="status-dot">
  </span> 校园里的每一程<small>一餐一送，安心到你身边。</small>
</div>
</aside>
<div class="workspace">
  <header class="topbar">
    <div class="top-title">校园外卖点餐与外卖柜代送系统</div>
    <div class="top-actions">
      <el-select v-if="roles.length > 1" :model-value="role" aria-label="切换身份" class="role-select" @change="switchRole">
        <el-option v-for="r in roles" :key="r" :label="roleNames[r]" :value="r" />
      </el-select>
      <span class="user-name">{{ user?.username }}</span>
      <el-button text @click="logout">退出</el-button>
    </div>
  </header>
  <main>
    <router-view :key="route.fullPath" />
  </main>
  <footer>青禾校园 · 让一餐的距离，更近一点</footer>
</div>
<nav class="mobile-nav">
  <router-link v-for="link in links" :key="link.to" :to="link.to">
    <el-icon>
      <component :is="link.icon" />
    </el-icon>
    <span>{{ link.label }}</span>
  </router-link>
</nav>
</div>
</template>
