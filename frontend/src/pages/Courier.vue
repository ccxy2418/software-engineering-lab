<script setup>
import {onMounted, ref, reactive} from 'vue'
import {useRouter} from 'vue-router'
import {api} from '../api'
import {money, time, detailPath, toCents} from '../domain'
import {useAction, useLoader} from '../composables'
import Status from '../components/Status.vue'
import Feedback from '../components/Feedback.vue'
const hall = ref([]), mine = ref([]), areas = ref([]), tab = ref('hall'),
    filter = reactive({kind : '', cabinet : '', area_id : '', min : '', max : ''}),
    router = useRouter()
const {busy, error, uncertain, run, retry} = useAction()
const {loading, loadError, load} = useLoader(async () => {
  const q = {
    kind : filter.kind,
    cabinet : filter.cabinet,
    area_id : filter.area_id
  }
            if (filter.min !== '') q.fee_min = toCents(filter.min);
  if (filter.max !== '')
    q.fee_max = toCents(filter.max)
        ;
  [hall.value, mine.value, areas.value] =
      await Promise.all([ api.get('/tasks/hall', q), api.get('/tasks/mine'), api.get('/areas') ])
})
onMounted(load)
function claim(t) {
  const path = `/${t.kind === 'order' ? 'orders' : 'errands'}/${t.business_id}/claim`;
  run(() => api.post(path), b => router.push(detailPath(b)), load)
}
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">A LITTLE CLOSER, EVERY DELIVERY</span>
    <h1>校园里的每一程</h1>
    <p>顺路送一餐，把安心送到。</p>
  </div>
  <el-button :loading="loading" @click="load">刷新任务</el-button>
</div>
<div class="courier-banner">
  <div>
    <h2>接得清楚，送得安心。</h2>
    <p>普通点餐与柜代送，都在这里领取。</p>
  </div>
  <span>领取 → 取餐 → 送达</span>
</div>
<Feedback :error="loadError" @retry="load" />
<Feedback :error="error" :busy="busy" @retry="retry" />
<section class="panel" v-loading="loading">
  <el-tabs v-model="tab">
    <el-tab-pane label="任务大厅" name="hall">
      <el-form class="filter-bar" @submit.prevent="load">
        <el-select v-model="filter.kind" aria-label="任务类型">
          <el-option label="全部类型" value="" />
          <el-option label="校内点餐" value="order" />
          <el-option label="柜代送" value="errand" />
        </el-select>
        <el-input v-model="filter.cabinet" aria-label="柜点筛选" placeholder="柜点" clearable />
        <el-select v-model="filter.area_id" aria-label="送达区域" clearable placeholder="送达区域">
          <el-option v-for="a in areas" :key="a.id" :value="a.id" :label="a.name" />
        </el-select>
        <div class="price-range">
          <el-input v-model="filter.min" aria-label="最低配送费" placeholder="最低 ¥" />
          <span>—</span>
          <el-input v-model="filter.max" aria-label="最高配送费" placeholder="最高 ¥" />
        </div>
        <el-button native-type="submit" type="primary">筛选</el-button>
      </el-form>
      <el-empty v-if="!hall.length&&!loading" description="暂时没有可领取的任务，稍后刷新看看" />
      <div class="task-grid">
        <article v-for="t in hall" :key="t.id" class="task-card">
          <div class="row">
            <el-tag :type="t.kind==='order'?'primary':'warning'">{{ t.kind==='order'?'校内点餐':'柜代送' }}</el-tag>
            <span class="muted">#{{ t.business_id }}</span>
          </div>
          <h3>{{ t.kind==='order'?t.store_name:t.cabinet }}</h3>
          <p>送往 {{ areas.find(a=>a.id===t.area_id)?.name||`区域 ${t.area_id}` }}</p>
          <small>{{ time(t.published_at||t.created_at) }}</small>
          <div class="row task-bottom">
            <div>
              <small>配送费</small>
              <strong class="price">{{ money(t.fee) }}</strong>
            </div>
            <el-button type="primary" :loading="busy" :disabled="uncertain" @click="claim(t)">领取任务</el-button>
          </div>
        </article>
      </div>
    </el-tab-pane>
    <el-tab-pane label="我的任务" name="mine">
      <el-empty v-if="!mine.length&&!loading" description="还没有承接任务，去大厅看看吧" />
      <div class="order-list">
        <router-link v-for="t in mine" :key="t.id" :to="`/detail/${t.kind}/${t.business_id}`" class="order-card">
          <div class="order-icon">{{ t.kind==='order'?'餐':'送' }}</div>
          <div class="order-info">
            <div class="row">
              <strong>{{ t.kind==='order'?'校内点餐':'柜代送' }} #{{ t.business_id }}</strong>
              <Status :state="t.state" />
            </div>
            <p v-if="t.kind==='order'">商家／订单：<Status :state="t.business_state" />
          </p>
          <small>领取于 {{ time(t.claimed_at) }}</small>
        </div>
        <span>查看 →</span>
      </router-link>
    </div>
  </el-tab-pane>
</el-tabs>
</section></template>
