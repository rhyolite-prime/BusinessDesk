using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using Castle.MicroKernel.SubSystems.Conversion;
using System.ComponentModel.DataAnnotations.Schema;

namespace RhyolitePos.Models
{
    public class MonthlyProfitAggregate : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        public int Year { get; set; }
        [Column(TypeName = "jsonb")] public List<MonthlyProfit> AggregateList { get; set; }
        public int TenantId { get; set; }
    }
}
