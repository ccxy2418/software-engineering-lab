<script setup>
import {reactive} from 'vue'
import {useRouter} from 'vue-router'
import {Bowl, Bicycle, Box} from '@element-plus/icons-vue'
import {login, role, homeFor} from '../session'
import {useAction} from '../composables'
import Feedback from '../components/Feedback.vue'
const form = reactive({username : '', password : ''}), router = useRouter()
const {busy, error, run, retry} = useAction()
function submit() {
  const body = {...form};
  run(() => login(body), () => router.push(homeFor(role.value)))
}
</script>
<template><div class="login-page">
  <section class="login-story">
    <div class="brand light">
      <span class="brand-mark">
        <el-icon>
          <Bowl />
        </el-icon>
      </span>
      <span>青禾校园<small>CAMPUS DELIVERY</small>
    </span>
  </div>
  <div class="login-copy">
    <span class="eyebrow">一餐一送，刚刚好</span>
    <h1>认真生活，<br>好好吃饭。</h1>
    <p>校内好味道，下课就能到。<br>柜里的那份热饭，也有人帮你送。</p>
    <div class="login-chips">
      <span>
        <el-icon>
          <Bowl />
        </el-icon> 校内点餐</span>
        <span>
          <el-icon>
            <Box />
          </el-icon> 外卖柜代送</span>
          <span>
            <el-icon>
              <Bicycle />
            </el-icon> 校园配送</span>
          </div>
        </div>
        <div class="login-bottom">YOUR CAMPUS. YOUR EVERYDAY.</div>
      </section>
      <section class="login-panel">
        <div class="login-form">
          <span class="eyebrow">欢迎回来</span>
          <h2>登录青禾校园</h2>
          <p class="muted">用一个账号，连接校园里的每一餐。</p>
          <Feedback :error="error" :busy="busy" @retry="retry" />
          <el-form label-position="top" @submit.prevent="submit">
            <el-form-item label="账号">
              <el-input v-model="form.username" autocomplete="username" placeholder="请输入账号" size="large" />
            </el-form-item>
            <el-form-item label="密码">
              <el-input v-model="form.password" type="password" show-password autocomplete="current-password" placeholder="请输入密码" size="large" />
            </el-form-item>
            <el-button type="primary" size="large" class="full-width" native-type="submit" :loading="busy" :disabled="!form.username || !form.password">登录</el-button>
          </el-form>
          <p class="login-help">支持顾客、商家、配送员与管理员。<br>登录后可切换已开通的身份。</p>
        </div>
      </section>
    </div></template>
