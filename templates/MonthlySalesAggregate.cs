using Abp.Domain.Entities.Auditing;
using Abp.Domain.Entities;
using Castle.MicroKernel.SubSystems.Conversion;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class MonthlySalesAggregate : FullAuditedEntity<Guid>, IMustHaveTenant
    {
        public int Year { get; set; }
        [Column(TypeName = "jsonb")] public List<MonthlySaleAggregate> AggregateList { get; set; }
        public int TenantId { get; set; }
    }
}
