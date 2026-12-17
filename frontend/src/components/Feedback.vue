<script setup>
defineProps({error : String, busy : Boolean})
defineEmits([ 'retry' ])
</script>
<template><div v-if="error" class="feedback" role="alert">
  <el-alert :title="error" type="error" :closable="false" show-icon />
  <el-button :loading="busy" @click="$emit('retry')">重试</el-button>
</div></template>
