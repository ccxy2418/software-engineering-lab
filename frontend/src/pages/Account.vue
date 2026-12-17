<script setup>
import {onMounted} from 'vue'
import {api} from '../api'
import {user, refreshUser} from '../session'
import {qualifications} from '../domain'
import {useAction} from '../composables'
import Feedback from '../components/Feedback.vue'
const {busy, error, run, retry} = useAction()
onMounted(() => run(refreshUser))
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">YOUR CAMPUS IDENTITY</span>
    <h1>个人中心</h1>
    <p>一份账号，多一份校园连接。</p>
  </div>
</div>
<section class="panel narrow">
  <Feedback :error="error" @retry="retry" />
  <h2>{{ user?.username }}</h2>
  <p class="muted">账号编号 #{{ user?.id }}</p>
  <el-divider />
  <h3>校园配送资格</h3>
  <p>当前状态：<el-tag>{{ qualifications[user?.qualification] }}</el-tag>
</p>
<p class="muted">审核通过后可切换配送员身份，同时保留顾客身份。</p>
<el-button v-if="['none','rejected'].includes(user?.qualification)" type="primary" :loading="busy" @click="run(()=>api.post('/qualification/apply'),refreshUser)">申请配送资格</el-button>
<el-button :loading="busy" @click="run(refreshUser)">刷新审核结果</el-button>
</section></template>
