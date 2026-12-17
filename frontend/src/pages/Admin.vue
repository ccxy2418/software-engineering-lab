<script setup>
import {ref, onMounted, computed} from 'vue'
import {api} from '../api'
import {money, time, qualifications} from '../domain'
import {useAction, useLoader} from '../composables'
import OrderCards from '../components/OrderCards.vue'
import Feedback from '../components/Feedback.vue'
const users = ref([]), summary = ref([]), orders = ref([]), logs = ref([]),
    tab = ref('qualifications'), qualification = ref('pending')
const reviewUsers = computed(
    () => users.value.filter(u => !qualification.value || u.qualification === qualification.value))
const exceptions = computed(() => orders.value.filter(b => b.state === 'exception'))
const failedRefunds = computed(() => orders.value.filter(b => b.refund_state === 'failed'))
const {busy, error, uncertain, run, retry} = useAction()
const {loading, loadError, load} = useLoader(async () => {
  const [us, sm, os, es, ls] = await Promise.all([
    api.get('/admin/users'), api.get('/admin/summary'), api.get('/orders'), api.get('/errands'),
    api.get('/admin/logs')
  ]);
  users.value = us;
  summary.value = sm;
  orders.value = [...os, ...es ].sort((a, b) => b.id - a.id);
  logs.value = ls
})
onMounted(load)
function review(id, state) {
  const p = {state};
  run(() => api.post(`/admin/users/${id}/qualification`, p), load, load)
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">CAMPUS OPERATIONS</span>
    <h1>平台管理</h1>
    <p>让每一份信任，都有回应。</p>
  </div>
  <el-button :loading="loading" @click="load">刷新数据</el-button>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<div class="stats-grid">
  <div class="stat-card">
    <span>待审核申请</span>
    <strong>{{ users.filter(u=>u.qualification==='pending').length }}</strong>
    <small>配送资格开通审核</small>
  </div>
  <div class="stat-card">
    <span>待处理异常</span>
    <strong>{{ exceptions.length }}</strong>
    <small>领取后核实责任与处理决定</small>
  </div>
  <div class="stat-card">
    <span>退款失败</span>
    <strong>{{ failedRefunds.length }}</strong>
    <small>进入详情重试原退款业务</small>
  </div>
</div>
<section class="panel" v-loading="loading">
  <el-tabs v-model="tab">
    <el-tab-pane label="配送资格" name="qualifications">
      <el-select v-model="qualification" class="state-select" aria-label="资格状态">
        <el-option label="全部账号" value="" />
        <el-option v-for="(label,value) in qualifications" :key="value" :label="label" :value="value" />
      </el-select>
      <el-table :data="reviewUsers" stripe>
        <el-table-column prop="id" label="账号 ID" width="100" />
        <el-table-column prop="username" label="用户名" min-width="160" />
        <el-table-column label="资格状态" width="130">
          <template #default="{row}">
            <el-tag>{{ qualifications[row.qualification] }}</el-tag>
          </template>
        </el-table-column>
        <el-table-column label="审核时间" min-width="170">
          <template #default="{row}">{{ time(row.reviewed_at) }}</template>
        </el-table-column>
        <el-table-column label="操作" min-width="200">
          <template #default="{row}">
            <template v-if="row.qualification==='pending'">
              <el-button size="small" type="primary" :disabled="busy||uncertain" @click="review(row.id,'active')">通过</el-button>
              <el-button size="small" :disabled="busy||uncertain" @click="review(row.id,'rejected')">拒绝</el-button>
            </template>
            <el-button v-if="row.qualification==='active'" size="small" type="danger" plain :disabled="busy||uncertain" @click="review(row.id,'disabled')">停用资格</el-button>
            <el-button v-if="row.qualification==='disabled'" size="small" :disabled="busy||uncertain" @click="review(row.id,'active')">恢复资格</el-button>
          </template>
        </el-table-column>
      </el-table>
    </el-tab-pane>
    <el-tab-pane label="配送异常" name="exceptions">
      <p class="muted">进入详情领取处理权限后，核实原因并作出决定。</p>
      <OrderCards :items="exceptions" />
    </el-tab-pane>
    <el-tab-pane label="退款处理" name="refunds">
      <OrderCards :items="failedRefunds" />
    </el-tab-pane>
    <el-tab-pane label="业务汇总" name="summary">
      <el-table :data="summary">
        <el-table-column label="业务">
          <template #default="{row}">{{ row.kind==='order'?'普通点餐':'柜代送' }}</template>
        </el-table-column>
        <el-table-column prop="count" label="订单数" />
        <el-table-column v-for="[key,label] in [['paid','实付'],['refunded','成功退款'],['settled','配送结算'],['net_received','净收金额']]" :key="key" :label="label" min-width="120">
          <template #default="{row}">{{ money(row[key]) }}</template>
        </el-table-column>
      </el-table>
    </el-tab-pane>
    <el-tab-pane label="业务日志" name="logs">
      <p class="muted">最近 200 条有效日志，保存期限为 7 天。</p>
      <el-table :data="logs" stripe max-height="560">
        <el-table-column prop="id" label="ID" width="70" />
        <el-table-column label="时间" min-width="180">
          <template #default="{row}">{{ time(row.created_at) }}</template>
        </el-table-column>
        <el-table-column prop="user_id" label="操作人" width="90" />
        <el-table-column prop="business_id" label="业务编号" width="95" />
        <el-table-column prop="action" label="操作" min-width="230" />
        <el-table-column prop="result" label="结果" min-width="180" />
      </el-table>
    </el-tab-pane>
  </el-tabs>
</section>
<p class="muted small">账号列表最多 200 条；异常与退款工作台基于每类业务最近 100 条记录。</p></template>
