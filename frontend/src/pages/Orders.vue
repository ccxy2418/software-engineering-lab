<script setup>
import {computed, onMounted, ref} from 'vue'
import {api} from '../api'
import {useLoader} from '../composables'
import {states} from '../domain'
import OrderCards from '../components/OrderCards.vue'
import Feedback from '../components/Feedback.vue'
const kind = ref('order'), state = ref(''), orders = ref([]), errands = ref([])
const items = computed(() => kind.value === 'order' ? orders.value : errands.value)
const {loading, loadError, load} =
    useLoader(async () => {[orders.value, errands.value] = await Promise.all([
                api.get('/orders', {scope : 'owner', state : state.value}),
                api.get('/errands', {scope : 'owner', state : state.value})
              ])})
onMounted(load)
</script>
<template><div class="page-heading">
  <div>
    <span class="eyebrow">EVERY ORDER, IN SIGHT</span>
    <h1>我的订单</h1>
    <p>一餐的进度，一送的安心。</p>
  </div>
  <el-button :loading="loading" @click="load">刷新列表</el-button>
</div>
<section class="panel">
  <div class="row wrap">
    <el-radio-group v-model="kind">
      <el-radio-button value="order">校内点餐</el-radio-button>
      <el-radio-button value="errand">柜代送</el-radio-button>
    </el-radio-group>
    <el-select v-model="state" aria-label="订单状态" class="state-select" @change="load">
      <el-option label="全部状态" value="" />
      <el-option v-for="(name,key) in states" :key="key" :label="name" :value="key" />
    </el-select>
  </div>
  <Feedback :error="loadError" @retry="load" />
  <div v-loading="loading">
    <OrderCards :items="items" />
  </div>
  <p class="muted small">展示最近 100 条符合条件的记录。</p>
</section></template>
